#include <qcodex/render/staging_budget.hpp>
#include <qcodex/measurement/scope.hpp>
#include <mutex>

namespace qcodex::render {
    struct StagingBudget::State {
        std::shared_ptr<memory::Budget> cpu;
        std::mutex mutex;
        std::size_t used = 0;
    };
    StagingBudget::StagingBudget(std::shared_ptr<memory::Budget> cpu) : state(std::make_shared<State>()) {
        state->cpu = std::move(cpu);
    }
    std::size_t StagingBudget::maximum_chunk() const {
        // 一份映射主机缓冲和一份最坏情况 CPU 生成暂存；按 Vulkan 复制对齐。
        return std::max<std::size_t>(4, (state->cpu->policy().staging / 16) & ~std::size_t{3});
    }
    std::shared_ptr<const void> StagingBudget::reserve(std::size_t bytes) {
        struct Lease {
            std::shared_ptr<State> state;
            memory::Lease memory;
            std::size_t bytes = 0;
            ~Lease() {
                if (state) {
                    const std::lock_guard lock(state->mutex);
                    state->used -= bytes;
                }
            }
        };
        auto lease = std::make_shared<Lease>();
        diagnostics::Failure failure;
        if (bytes > maximum_chunk() || !state->cpu->reserve(bytes * 2, lease->memory, failure)) {
            return {};
        }
        const std::lock_guard lock(state->mutex);
        if (bytes > state->cpu->policy().staging - state->used) {
            return {};
        }
        state->used += bytes;
        lease->bytes = bytes;
        lease->state = state;
        lease->memory.observe(bytes);
        QCODEX_MEASURE_QUEUE(Render::StagingRequestedBytes, state->used);
        return lease;
    }
}
