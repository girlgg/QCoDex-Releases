#include "compute.hpp"
#include <qcodex/render/device_cache.hpp>
#include <qcodex/shader/compiler.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <cstring>
namespace qcodex::recovery {
    namespace {
        // 以两个 32 位字表示低 63 位。将 0x100000001b3 分解为 2^40 + 435。
        constexpr auto kernel = R"hlsl(
[[vk::binding(0,0)]] StructuredBuffer<uint> words;
[[vk::binding(1,0)]] RWStructuredBuffer<uint> found;
[numthreads(64,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
 uint i=tid.x;
 if(i>=words[0]*words[1]) return;
 uint p=4+2*(i/words[1]);
 uint lo=words[p],hi=words[p+1];
 uint s=2052+33*(i%words[1]);
 for(uint k=0;k<words[s];++k){
   lo^=words[s+1+k];
   uint carry=((lo>>16)*435+(((lo&65535)*435)>>16))>>16;
   hi=(hi*435+(lo<<8)+carry)&0x7fffffff;
   lo*=435;
 }
 if(i==0){found[4097]=lo;found[4098]=hi;}
 uint a=0,b=words[2];
 while(a<b){
   uint m=(a+b)>>1;
   uint at=words[3]+2*m;
   uint x=words[at],y=words[at+1];
   if(x==lo&&y==hi){
     uint slot;
     InterlockedAdd(found[0],1,slot);
     if(slot<4096) found[slot+1]=i;
     return;
   }
   if(y<hi||(y==hi&&x<lo)) a=m+1;
   else b=m;
 }
}
)hlsl";
    }
    bool dispatch(Buffers &buffers,
        render::DeviceCache &cache,
        std::span<const names::Key> prefixes,
        std::span<const std::string> tails,
        std::span<const names::Key> targets,
        const std::function<void()> &run_cpu,
        std::vector<std::uint32_t> &hits,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        try {
            static const auto artifact = []() -> shader::SharedArtifact {
                auto compiled = std::make_shared<shader::Artifact>();
                diagnostics::Failure issue;
                if (!shader::compile({"name-recovery.hlsl", std::string(kernel), "main", shader::Stage::compute},
                        *compiled,
                        issue)) {
                    return {};
                }
                return compiled;
            }();
            std::shared_ptr<render::Program> program;
            std::shared_ptr<render::ComputePipeline> pipeline;
            std::unique_ptr<render::Bindings> bindings;
            if (!artifact || !cache.program({artifact}, program, failure, stop) ||
                !cache.compute(program, pipeline, failure, stop) ||
                !render::Bindings::open(program, bindings, failure)) {
                return false;
            }
            std::vector<std::uint32_t> data{static_cast<std::uint32_t>(prefixes.size()),
                static_cast<std::uint32_t>(tails.size()),
                static_cast<std::uint32_t>(targets.size()),
                0};
            auto push = [&](names::Key key) {
                data.push_back(static_cast<std::uint32_t>(key));
                data.push_back(static_cast<std::uint32_t>(key >> 32));
            };
            for (auto p : prefixes) {
                push(p);
            }
            data[3] = 2052 + static_cast<std::uint32_t>(tails.size()) * 33;
            if (!buffers.input) {
                data.resize(2052);
                for (const auto &tail : tails) {
                    const auto start = data.size();
                    data.resize(start + 33);
                    data[start] = static_cast<std::uint32_t>(tail.size());
                    std::copy(tail.begin(), tail.end(), data.begin() + start + 1);
                }
                for (auto t : targets) {
                    push(t);
                }
                buffers.input = std::make_shared<vulkan::Buffer>(cache.context(),
                    data.size() * 4,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
                buffers.output = std::make_shared<vulkan::Buffer>(
                    cache.context(), 4099 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
            }
            auto &input = *buffers.input;
            auto &output = *buffers.output;
            input.write(std::as_bytes(std::span(data)));
            const std::uint32_t zero = 0;
            output.write(std::as_bytes(std::span(&zero, 1)));
            vulkan::CommandBatch batch(cache.context());
            if (!bindings->buffer(0, 0, input, failure) || !bindings->buffer(0, 1, output, failure) ||
                !pipeline->record(batch.commands(), *bindings, {(data[0] * data[1] + 63) / 64, 1, 1}, failure)) {
                return false;
            }
            VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            cache.context()->api().vkCmdPipelineBarrier(batch.commands(),
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_PIPELINE_STAGE_HOST_BIT,
                0,
                1,
                &barrier,
                0,
                nullptr,
                0,
                nullptr);
            batch.submit();
            run_cpu();
            batch.wait();
            const auto bytes = output.read();
            std::uint32_t size = 0;
            std::memcpy(&size, bytes.data(), 4);
            names::Key reference = prefixes.front(), sample = 0;
            for (unsigned char c : tails.front()) {
                reference = (reference ^ c) * 0x100000001b3ULL;
            }
            std::memcpy(&sample, bytes.data() + 4097 * 4, 8);
            if (size > 4096 || sample != (reference & INT64_MAX)) {
                return false;
            }
            hits.resize(size);
            if (size) {
                std::memcpy(hits.data(), bytes.data() + 4, size * 4);
            }
            return true;
        } catch (const std::exception &e) {
            failure = {"compute_failed", e.what()};
            return false;
        }
    }
}
