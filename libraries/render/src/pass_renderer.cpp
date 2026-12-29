#include <qcodex/render/scene_source.hpp>
#include <qcodex/vulkan/measurement.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/device_cache.hpp>
#include "pass_resource_key.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <map>
#include <unordered_map>
#include <qcodex/jobs/parallel_for.hpp>
#include <set>
#include <chrono>
#include <tuple>
#include <cstdlib>
#include <iostream>
#include <syncstream>

namespace qcodex::render {
    namespace {
        constexpr auto host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        constexpr auto writes = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR | VK_ACCESS_SHADER_WRITE_BIT |
            VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT;
        VkPipelineStageFlags shader_stages(VkShaderStageFlags value) {
            VkPipelineStageFlags result = 0;
            if (value & VK_SHADER_STAGE_VERTEX_BIT) {
                result |= VK_PIPELINE_STAGE_VERTEX_SHADER_BIT;
            }
            if (value & VK_SHADER_STAGE_FRAGMENT_BIT) {
                result |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            }
            if (value & VK_SHADER_STAGE_COMPUTE_BIT) {
                result |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            }
            return result;
        }
        bool shader_access(
            shader::ResourceKind kind, VkAccessFlags &operation_output, diagnostics::Failure &operation_failure) {
            using R = shader::ResourceKind;
            switch (kind) {
            case R::acceleration_structure: {
                operation_output = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
                return true;
            }
            case R::uniform_buffer: {
                operation_output = VK_ACCESS_UNIFORM_READ_BIT;
                return true;
            }
            case R::readonly_storage_buffer: {
            }
            case R::sampled_texture: {
            }
            case R::multisampled_texture: {
            }
            case R::depth_texture: {
            }
            case R::depth_multisampled_texture: {
            }
            case R::storage_texture_read: {
                operation_output = VK_ACCESS_SHADER_READ_BIT;
                return true;
            }
            case R::storage_buffer: {
            }
            case R::storage_texture_readwrite: {
                operation_output = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                return true;
            }
            case R::storage_texture_write: {
                operation_output = VK_ACCESS_SHADER_WRITE_BIT;
                return true;
            }
            case R::sampler: {
                operation_output = 0;
                return true;
            }
            default: {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.pass-renderer.unsupported_pass_resource_access")};
                return false;
            }
            }
        }
        bool storage_image(shader::ResourceKind kind) {
            return kind == shader::ResourceKind::storage_texture_read ||
                kind == shader::ResourceKind::storage_texture_write ||
                kind == shader::ResourceKind::storage_texture_readwrite;
        }
    } // namespace
    bool prepare_pass_shader(PassPlan &plan,
        const PassSource &source,
        const std::string &entry,
        shader::Stage stage,
        shader::SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (!source.text) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.pass-renderer.a_pass_shader_requires_source_text")};
            return false;
        }
        const auto unit = scene_entry_source(source.text, entry, stage);
        const auto owned = std::ranges::find_if(plan.shaders, [&](const PassShader &saved) {
            const auto &a = *saved.artifact;
            return (saved.source == unit || (saved.source && *saved.source == *unit)) &&
                a.compiler == shader::compiler_revision() && a.reflection.entry_point == entry &&
                a.reflection.stage == stage;
        });
        if (owned != plan.shaders.end()) {
            operation_output = owned->artifact;
            return true;
        }
        const shader::Request request{source.name, unit, entry, stage};
        shader::SharedArtifact artifact;
        if (plan.compilation) {
            qcodex::shader::SharedArtifact compiled;
            if (!plan.compilation->compile(request, compiled, operation_failure, cancel)) {
                return false;
            }
            artifact = std::move(compiled);
        } else {
            qcodex::shader::Artifact compiled;
            if (!shader::compile(request, compiled, operation_failure, cancel)) {
                return false;
            }
            artifact = std::make_shared<const shader::Artifact>(std::move(compiled));
        }
        plan.shaders.push_back({std::move(artifact), unit});
        operation_output = plan.shaders.back().artifact;
        return true;
    }

    struct PreparedPassPlan {
        struct Binding {
            std::uint32_t group, binding;
            std::size_t index;
            bool initializes, sample_stencil;
        };
        struct Step {
            shader::SharedArtifact first, fragment;
            std::vector<Binding> bindings;
        };
        PassPlan graph;
        std::vector<Step> steps;
        /// @brief 按实际不可变定义去重，由 graph 保活地址。依赖设备句柄的 BLAS 在各槽分配后确定。
        std::unordered_map<const PassResource::Value *, std::string> immutable_keys;

        bool identify(diagnostics::Failure &failure, std::stop_token cancel) {
            QCODEX_MEASURE_SCOPE(Render::IdentifyImmutable);
            struct Pending {
                const PassResource *definition;
                std::string *key;
            };
            std::vector<Pending> pending;
            for (const auto &definition : graph.resources) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (definition.immutable && !std::holds_alternative<PassAccelerationStructure>(definition.value())) {
                    const auto [it, added] = immutable_keys.try_emplace(&definition.value());
                    if (added) {
                        pending.push_back({&definition, &it->second});
                    }
                }
            }
            QCODEX_MEASURE_QUEUE(Render::ImmutableDefinitions, pending.size());
            const auto identify_one = [&](std::size_t index, diagnostics::Failure &issue) {
                const auto &[definition, key] = pending[index];
                return graph.device_programs
                    ? graph.device_programs->immutable_resource_key(*definition, *key, issue, cancel)
                    : pass_resource_key(*definition, *key, issue, cancel);
            };
            // 小计划沿用调用线程，大计划只并行读取不可变来源，不并行创建 GPU 资源。
            return jobs::parallel_for(
                pending.size(), std::min<std::size_t>(8, 1 + pending.size() / 128), identify_one, failure, cancel);
        }
    };

    bool prepare_pass_plan(PassPlan plan,
        std::shared_ptr<const PreparedPassPlan> &output,
        std::uint64_t &identity_ns,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Render::FreezePlan);
        auto result = std::make_shared<PreparedPassPlan>();
        std::unordered_map<std::string_view, std::size_t> indices;
        indices.reserve(plan.resources.size());
        for (std::size_t i = 0; i < plan.resources.size(); ++i) {
            indices.emplace(plan.resources[i].id, i);
        }
        std::size_t graphics_candidates = 0, graphics_used = 0, compute_candidates = 0, compute_used = 0;
        std::size_t binding_bytes = 0;
        result->steps.reserve(plan.passes.size());
        std::vector<std::pair<std::uint32_t, std::uint32_t>> points;
        for (auto &pass : plan.passes) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &step = result->steps.emplace_back();
            std::vector<PassBinding> *mapping = nullptr;
            auto *graphics = std::get_if<PassGraphics>(&pass.value);
            if (graphics) {
                mapping = &graphics->bindings;
                if (!prepare_pass_shader(
                        plan, graphics->source, graphics->vertex, shader::Stage::vertex, step.first, failure, cancel) ||
                    (!graphics->fragment.empty() &&
                        !prepare_pass_shader(plan,
                            graphics->source,
                            graphics->fragment,
                            shader::Stage::fragment,
                            step.fragment,
                            failure,
                            cancel))) {
                    return false;
                }
            } else if (auto *compute = std::get_if<PassCompute>(&pass.value)) {
                mapping = &compute->bindings;
                if (!prepare_pass_shader(
                        plan, compute->source, compute->entry, shader::Stage::compute, step.first, failure, cancel)) {
                    return false;
                }
            }
            if (mapping) {
                // 与 Program 合并阶段的键顺序一致。设备布局和阶段兼容性仍由 Program 核验。
                points.clear();
                for (const auto *artifact : {step.first.get(), step.fragment.get()}) {
                    if (artifact) {
                        for (const auto &resource : artifact->reflection.resources) {
                            points.emplace_back(resource.group, resource.binding);
                        }
                    }
                }
                std::ranges::sort(points);
                points.erase(std::unique(points.begin(), points.end()), points.end());
                step.bindings.reserve(points.size());
                for (const auto &[group, binding] : points) {
                    const PassBinding *input = nullptr;
                    for (const auto &candidate : *mapping) {
                        if (candidate.group != group || candidate.binding != binding) {
                            continue;
                        }
                        if (input &&
                            (input->resource != candidate.resource || input->initializes != candidate.initializes ||
                                input->sample_stencil != candidate.sample_stencil)) {
                            failure = {"invalid_render_input",
                                "Conflicting descriptor in " + pass.name + " at " + std::to_string(group) + "/" +
                                    std::to_string(binding)};
                            return false;
                        }
                        input = &candidate;
                    }
                    if (!input) {
                        failure = {"invalid_render_input",
                            localization::message("message.pass-renderer.missing_descriptor_2",
                                {pass.name, std::to_string(group), std::to_string(binding)})};
                        return false;
                    }
                    const auto found = indices.find(input->resource);
                    if (found == indices.end()) {
                        failure = {"invalid_render_input",
                            localization::message("message.pass-renderer.unknown_pass_resource", {input->resource})};
                        return false;
                    }
                    step.bindings.push_back({group, binding, found->second, input->initializes, input->sample_stencil});
                }
                (graphics ? graphics_candidates : compute_candidates) += mapping->size();
                (graphics ? graphics_used : compute_used) += step.bindings.size();
                binding_bytes += step.bindings.capacity() * sizeof(PreparedPassPlan::Binding);
                std::vector<PassBinding>().swap(*mapping);
            }
            if (plan.progress) {
                plan.progress->completed.fetch_add(1, std::memory_order_relaxed);
            }
        }
        QCODEX_MEASURE_COUNT(Render::GraphicsCandidates, graphics_candidates);
        QCODEX_MEASURE_COUNT(Render::GraphicsBindings, graphics_used);
        QCODEX_MEASURE_COUNT(Render::ComputeCandidates, compute_candidates);
        QCODEX_MEASURE_COUNT(Render::ComputeBindings, compute_used);
        QCODEX_MEASURE_COUNT(Render::PlanBindingBytes, binding_bytes);
        QCODEX_MEASURE_COUNT(Render::PlanDefinitionBytes,
            plan.resources.capacity() * sizeof(PassResource) + plan.passes.capacity() * sizeof(RenderPass) +
                result->steps.capacity() * sizeof(PreparedPassPlan::Step));
        result->graph = std::move(plan);
        const auto start = std::chrono::steady_clock::now();
        if (!result->identify(failure, cancel)) {
            return false;
        }
        identity_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
        output = std::move(result);
        return true;
    }
    /** @brief 同一 Context 中已完成上传 / 建立的不可变 GPU 分配；不保存文档 descriptor 或可变访问状态。 */
    struct ImmutableResourceAllocation {
        std::shared_ptr<vulkan::Image> image;
        std::shared_ptr<vulkan::Buffer> buffer;
        std::shared_ptr<vulkan::Sampler> sampler;
        std::shared_ptr<vulkan::AccelerationStructure> acceleration;
        std::vector<std::shared_ptr<const ImmutableResourceAllocation>> dependencies;
    };
    struct PassRenderer::Impl {
        struct State {
            VkPipelineStageFlags stages = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            VkAccessFlags access = 0;
            VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
        };
        struct Copy {
            std::size_t upload = 0, offset = 0, bytes = 0;
            VkBufferImageCopy region{};
        };
        struct Resource {
            std::shared_ptr<vulkan::Image> image;
            std::unique_ptr<vulkan::ImageView> sampled_depth;
            std::shared_ptr<vulkan::Buffer> buffer;
            std::shared_ptr<vulkan::Sampler> sampler;
            std::shared_ptr<vulkan::AccelerationStructure> acceleration;
            std::unique_ptr<vulkan::Buffer> ray_instances;
            std::vector<VkAccelerationStructureGeometryKHR> ray_geometry;
            std::vector<VkAccelerationStructureBuildRangeInfoKHR> ray_ranges;
            std::vector<std::string> ray_inputs;
            std::vector<std::shared_ptr<Resource>> ray_dependencies;
            std::vector<VkAccelerationStructureInstanceKHR> ray_values;
            std::vector<PassRayInstance> ray_placements;
            bool immutable = false, uploaded = true, acceleration_built = false, acceleration_dirty = true;
            std::shared_ptr<const PassResource::Value> source;
            std::vector<Copy> copies;
            std::size_t copied = 0;
            /// @brief 已排入后台准备的块数；与已录制 copied 分开，防止预取重复排队。
            std::size_t scheduled = 0;
            State state;
            bool instance_upload = false;
            std::vector<std::byte> host_value;
            bool host_value_valid = false;
            std::shared_ptr<const ImmutableResourceAllocation> shared_allocation;
        };
        /** @brief 同批复制块共享的映射缓冲；最后一个使用块的真实 fence 退休后释放预算及分配。 */
        struct StagingBlock {
            std::shared_ptr<std::vector<std::shared_ptr<const void>>> reservations =
                std::make_shared<std::vector<std::shared_ptr<const void>>>();
            std::unique_ptr<vulkan::Buffer> buffer;
            std::size_t bytes = 0;
        };
        struct Upload {
            std::shared_ptr<Resource> resource;
            std::string id;
            Copy copy;
            std::shared_ptr<const PassResource::Value> source;
            std::shared_ptr<StagingBlock> staging;
            std::size_t staging_offset = 0;
        };
        struct Batch {
            std::vector<Upload> uploads;
            std::unique_ptr<vulkan::TimestampIntervals> timestamps;
            std::uint32_t submitted = 0;
            std::uint64_t queue_ns = 0, prepare_ns = 0, staging_buffers = 0;
        };
        struct InFlight {
            std::shared_ptr<Batch> batch;
            std::uint32_t first = 0, count = 0;
        };
        jobs::Executor *jobs = nullptr;
        std::shared_ptr<StagingBudget> staging;
        jobs::TaskHandle preparation;
        std::shared_ptr<Batch> preparing, ready, staged;
        std::map<std::uint32_t, InFlight> in_flight;
        std::size_t frame_bytes = 0;
        UploadStatistics uploads;
        PassPreparationStatistics preparation_stats;
        /// @brief 单次录制的实际命令计数；在采集边界汇总，避免逐 draw 的 Tracy Plot 锁开销。
        struct RecordingCounters {
            std::uint64_t image_barriers = 0, buffer_barriers = 0, scopes = 0, graphics_binds = 0;
            std::uint64_t vertex_binds = 0, index_binds = 0, instances = 0, draw_items = 0;
            std::uint64_t descriptor_binds = 0, descriptor_sets = 0;
        } recording;
        std::set<std::string> watched_outputs, written_outputs;
        /** @brief 名称借自冻结计划或本槽加速结构。仅在名称地址和别名下标均相同时跨槽共享。 */
        struct Access {
            const std::string *id;
            VkPipelineStageFlags stages;
            VkAccessFlags access;
            VkImageLayout layout;
            bool attachment = false, discard = false;
            std::size_t input_index = 0;
            bool operator==(const Access &) const = default;
        };
        struct DescriptorInput {
            std::uint32_t group, binding;
            std::shared_ptr<Resource> resource;
            VkImageLayout layout;
            bool sample_stencil;
            bool operator==(const DescriptorInput &) const = default;
        };
        struct Prepared {
            struct DrawBuffers {
                Resource *instances = nullptr;
                std::vector<std::pair<std::uint32_t, VkBuffer>> vertices;
                VkBuffer indices = VK_NULL_HANDLE;
            };
            std::string name;
            std::shared_ptr<Program> program;
            // 描述符组共享时沿用同一帧槽中首次绑定所持有的模板视图。
            std::vector<std::unique_ptr<vulkan::ImageView>> stencil_views;
            std::unique_ptr<Bindings> bindings;
            std::shared_ptr<GraphicsPipeline> graphics;
            std::shared_ptr<ComputePipeline> compute;
            std::shared_ptr<const std::vector<Access>> access;
            std::vector<DescriptorInput> descriptors;
            std::vector<std::uint32_t> producers;
            std::vector<VkRenderingAttachmentInfo> colors;
            VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            std::vector<DrawBuffers> draws;
            Resource *source = nullptr, *destination = nullptr, *indirect = nullptr;
        };
        std::shared_ptr<vulkan::Context> context;
        std::shared_ptr<const PreparedPassPlan> plan;
        /// @brief 按槽中物理别名去重，顺序与 initial_inputs 一致。
        std::vector<Resource *> inputs;
        std::unordered_map<std::string, std::shared_ptr<Resource>> resources, reusable;
        std::vector<std::pair<std::string, std::shared_ptr<Resource>>> pending_uploads;
        /// @brief 分别跟踪录制完成和 CPU 排队完成的资源，准备可领先于提交。
        std::size_t upload_cursor = 0, preparation_cursor = 0;
        void advance_uploads() {
            while (upload_cursor < pending_uploads.size() && pending_uploads[upload_cursor].second->uploaded) {
                ++upload_cursor;
            }
        }
        std::map<std::string, std::shared_ptr<Program>> programs;
        std::map<std::string, std::shared_ptr<GraphicsPipeline>> graphics;
        std::map<std::string, std::shared_ptr<ComputePipeline>> computes;
        DescriptorPoolArena descriptor_pools;
        std::vector<Prepared> prepared;
        /// @brief resources / reusable 保活的待发布输入和 AS；只在所属提交 fence 退休后推进。
        std::vector<std::pair<const std::string *, Resource *>> pending_publications;
        /// @brief 同 pending_uploads 的物理资源顺序。退休时只检查本次新完成的上传。
        std::vector<const std::string *> upload_keys;
        std::size_t publication_cursor = 0;
        std::vector<Resource *> acceleration_resources;
        /// @brief 仅在排列变化时重验排序范围和生产者顺序。
        std::vector<std::uint32_t> validated_order;
        std::map<std::string, std::size_t> named_passes;
        // 以实际分配为单位追踪本次活动路径。分段录制时保留采样输出直到显示段。
        std::vector<std::uint8_t> initial_inputs, active_inputs;
        std::vector<Resource *> history_images, history_buffers;
        std::vector<std::pair<std::size_t, Resource *>> host_inputs;
        bool sampling_ready = false;
        bool slot_initialized = false;
        bool resource(const std::string &id, Resource *&operation_output, diagnostics::Failure &operation_failure) {
            const auto value = resources.find(id);
            if (value == resources.end()) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.pass-renderer.unknown_pass_resource", {id})};
                return false;
            }
            operation_output = value->second.get();
            return true;
        }
        bool image_access(VkCommandBuffer commands,
            const std::string &id,
            VkImageLayout layout,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure) {
            Impl::Resource *read_1;
            if (!resource(id, read_1, operation_failure)) {
                return false;
            }
            return image_access(commands, *read_1, layout, stages, access, operation_failure);
        }
        bool image_access(VkCommandBuffer commands,
            Resource &value,
            VkImageLayout layout,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure) {
            if (!value.image) {
                operation_failure =
                    diagnostics::Failure{"invalid_render_input", "Compiled image access targets another resource kind"};
                return false;
            }
            auto &state = value.state;
            if (state.layout != layout || ((state.access | access) & writes)) {
                ++recording.image_barriers;
                const auto &desc = value.image->description();
                vulkan::image_barrier(*context,
                    commands,
                    value.image->handle(),
                    state.layout,
                    layout,
                    state.stages,
                    state.access,
                    stages,
                    access,
                    VkImageSubresourceRange{desc.aspect, 0, desc.mip_levels, 0, desc.array_layers});
                state = {stages, access, layout};
            } else {
                state.stages |= stages;
                state.access |= access;
            }

            return true;
        }
        bool buffer_access(VkCommandBuffer commands,
            const std::string &id,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure) {
            Impl::Resource *read_1;
            if (!resource(id, read_1, operation_failure)) {
                return false;
            }
            return buffer_access(commands, *read_1, stages, access, operation_failure);
        }
        bool buffer_access(VkCommandBuffer commands,
            Resource &value,
            VkPipelineStageFlags stages,
            VkAccessFlags access,
            diagnostics::Failure &operation_failure) {
            if (!value.buffer) {
                operation_failure = diagnostics::Failure{
                    "invalid_render_input", "Compiled buffer access targets another resource kind"};
                return false;
            }
            if (access & writes) {
                value.host_value_valid = false;
            }
            auto &state = value.state;
            if ((state.access | access) & writes) {
                ++recording.buffer_barriers;
                VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
                barrier.srcAccessMask = state.access;
                barrier.dstAccessMask = access;
                barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.buffer = value.buffer->handle();
                barrier.size = VK_WHOLE_SIZE;
                context->api().vkCmdPipelineBarrier(
                    commands, state.stages, stages, 0, 0, nullptr, 1, &barrier, 0, nullptr);
                state = {stages, access, VK_IMAGE_LAYOUT_UNDEFINED};
            } else {
                state.stages |= stages;
                state.access |= access;
            }

            return true;
        }
        bool bind_resources(Prepared &pass,
            const std::vector<PreparedPassPlan::Binding> &mapping,
            std::span<const std::shared_ptr<Resource>> allocations,
            std::vector<Access> &accesses,
            const Prepared *previous,
            diagnostics::Failure &operation_failure) {
            QCODEX_MEASURE_SCOPE(Render::BindResources);
            const auto bindings = pass.program->bindings();
            if (bindings.size() != mapping.size()) {
                operation_failure = {"invalid_render_input", "Descriptor count mismatch in " + pass.name};
                return false;
            }
            pass.descriptors.reserve(bindings.size());
            for (std::size_t i = 0; i < bindings.size(); ++i) {
                const auto &expected = bindings[i].resource;
                const auto &input = mapping[i];
                if (expected.group != input.group || expected.binding != input.binding) {
                    operation_failure = {"invalid_render_input",
                        localization::message("message.pass-renderer.missing_descriptor", {pass.name})};
                    return false;
                }
                const auto &value = allocations[input.index];
                const auto layout = value->image
                    ? (storage_image(expected.kind) ? VK_IMAGE_LAYOUT_GENERAL
                              : (value->image->description().aspect & VK_IMAGE_ASPECT_DEPTH_BIT)
                              ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                              : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
                    : VK_IMAGE_LAYOUT_UNDEFINED;
                if (input.sample_stencil &&
                    (!value->sampled_depth || bindings[i].descriptor != VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)) {
                    operation_failure = {
                        "invalid_render_input", "Stencil sampling requires a depth-stencil image in " + pass.name};
                    return false;
                }
                pass.descriptors.push_back({expected.group, expected.binding, value, layout, input.sample_stencil});
            }
            std::vector<std::uint32_t> shared;
            if (previous && previous->program && previous->program->key() == pass.program->key()) {
                for (std::uint32_t group = 0; group < pass.program->set_layouts().size(); ++group) {
                    const auto select = [&](const auto &all) {
                        std::vector<DescriptorInput> selected;
                        for (const auto &input : all) {
                            if (input.group == group) {
                                selected.push_back(input);
                            }
                        }
                        return selected;
                    };
                    if (select(pass.descriptors) == select(previous->descriptors)) {
                        shared.push_back(group);
                    }
                }
            }
            std::unique_ptr<Bindings> read_1;
            if (!Bindings::open(pass.program,
                    read_1,
                    operation_failure,
                    previous ? previous->bindings.get() : nullptr,
                    shared,
                    &descriptor_pools)) {
                return false;
            }
            pass.bindings = std::move(read_1);
            for (std::size_t i = 0; i < bindings.size(); ++i) {
                const auto &reflected = bindings[i];
                const auto &expected = reflected.resource;
                const auto &id = plan->graph.resources[mapping[i].index].id;
                auto &value = *pass.descriptors[i].resource;
                VkAccessFlags access;
                if (!shader_access(expected.kind, access, operation_failure)) {
                    return false;
                }
                if (value.immutable && (access & VK_ACCESS_SHADER_WRITE_BIT)) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message(
                            "message.pass-renderer.immutable_resource_used_for_shader_writes", {id})};
                    return false;
                }
                const auto stages = shader_stages(reflected.stages);
                VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
                if (reflected.descriptor == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR) {
                    if (!value.acceleration) {
                        operation_failure =
                            diagnostics::Failure{"invalid_render_input", "Pass requires an acceleration structure"};
                        return false;
                    }
                    if (!pass.bindings->shares(expected.group)) {
                        if (!pass.bindings->acceleration_structure(
                                expected.group, expected.binding, *value.acceleration, operation_failure)) {
                            return false;
                        }
                    }
                } else if (reflected.descriptor == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ||
                    reflected.descriptor == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
                    if (!value.buffer) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            qcodex::localization::message(
                                "message.pass-renderer.pass_descriptor_requires_a_buffer", {id})};
                        return false;
                    }
                    if (!pass.bindings->shares(expected.group)) {
                        if (!pass.bindings->buffer(
                                expected.group, expected.binding, *value.buffer, operation_failure)) {
                            return false;
                        }
                    }
                } else if (reflected.descriptor == VK_DESCRIPTOR_TYPE_SAMPLER) {
                    if (!value.sampler) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            qcodex::localization::message(
                                "message.pass-renderer.pass_descriptor_requires_a_sampler", {id})};
                        return false;
                    }
                    if (!pass.bindings->shares(expected.group)) {
                        if (!pass.bindings->image(expected.group,
                                expected.binding,
                                {value.sampler->handle(), VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED},
                                operation_failure)) {
                            return false;
                        }
                    }
                } else {
                    if (!value.image) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            qcodex::localization::message(
                                "message.pass-renderer.pass_descriptor_requires_an_image", {id})};
                        return false;
                    }
                    layout = storage_image(expected.kind) ? VK_IMAGE_LAYOUT_GENERAL
                        : (value.image->description().aspect & VK_IMAGE_ASPECT_DEPTH_BIT)
                        ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                        : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    if (!pass.bindings->shares(expected.group)) {
                        auto view = value.sampled_depth ? value.sampled_depth->handle() : value.image->view();
                        if (mapping[i].sample_stencil) {
                            auto &stencil =
                                pass.stencil_views.emplace_back(std::make_unique<vulkan::ImageView>(value.image,
                                    VK_IMAGE_VIEW_TYPE_2D,
                                    VkImageSubresourceRange{
                                        VK_IMAGE_ASPECT_STENCIL_BIT, 0, value.image->description().mip_levels, 0, 1}));
                            view = stencil->handle();
                        }
                        if (!pass.bindings->image(
                                expected.group, expected.binding, {VK_NULL_HANDLE, view, layout}, operation_failure)) {
                            return false;
                        }
                    }
                }
                if (mapping[i].initializes) {
                    if (!(access & VK_ACCESS_SHADER_WRITE_BIT)) {
                        operation_failure = {
                            "invalid_render_input", "Read-only binding cannot initialize " + id + " in " + pass.name};
                        return false;
                    }
                    access &= ~VK_ACCESS_SHADER_READ_BIT;
                }
                if (access) {
                    accesses.push_back({&id, stages, access, layout});
                }
            }

            return true;
        }
    };
    PassRenderer::PassRenderer() : impl(std::make_unique<Impl>()) {}
    bool PassRenderer::open(std::shared_ptr<vulkan::Context> context,
        std::shared_ptr<const PreparedPassPlan> plan,
        jobs::Executor &jobs,
        std::shared_ptr<StagingBudget> staging,
        std::unique_ptr<PassRenderer> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const PassRenderer *previous,
        const PassRenderer *programs,
        const PassRenderer *same_view) {
        auto value = std::unique_ptr<PassRenderer>(new PassRenderer());
        if (!value->initialize(std::move(context),
                std::move(plan),
                jobs,
                std::move(staging),
                operation_failure,
                std::move(cancel),
                previous,
                programs,
                same_view)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool PassRenderer::initialize(std::shared_ptr<vulkan::Context> context,
        std::shared_ptr<const PreparedPassPlan> plan,
        jobs::Executor &jobs,
        std::shared_ptr<StagingBudget> staging,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const PassRenderer *previous,
        const PassRenderer *programs,
        const PassRenderer *same_view) try {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.pass-renderer.a_pass_renderer_requires_a_native_device")};
            return false;
        }
        if (!staging) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.pass-renderer.a_pass_renderer_requires_the_shared_staging_budget")};
            return false;
        }
        auto &self = *impl;
        self.context = std::move(context);
        if (!plan || (same_view && same_view->impl->plan != plan)) {
            operation_failure = {"invalid_render_input", "Frame slots require the same prepared view plan"};
            return false;
        }
        self.plan = std::move(plan);
        self.jobs = &jobs;
        self.staging = std::move(staging);
        const auto started = std::chrono::steady_clock::now();
        QCODEX_MEASURE_SCOPE(Render::Prepare);

        if (self.plan->graph.device_programs && self.plan->graph.device_programs->context() != self.context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.pass-renderer.pass_program_cache_belongs_to_another_native_device")};
            return false;
        }
        if (previous && previous->impl->context != self.context) {
            previous = nullptr;
        }
        if (programs && programs->impl->context != self.context) {
            programs = nullptr;
        }
        if (same_view && same_view->impl->context != self.context) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "View history belongs to another device"};
            return false;
        }
        const auto acquire = [&](auto &current,
                                 const auto *prior,
                                 const auto *shared,
                                 const std::string &key,
                                 auto create,
                                 typename std::decay_t<decltype(current)>::mapped_type &operation_output,
                                 diagnostics::Failure &operation_failure) {
            if (const auto found = current.find(key); found != current.end()) {
                operation_output = found->second;
                return true;
            }
            if (shared) {
                if (const auto found = shared->find(key); found != shared->end()) {
                    current.emplace(key, found->second);
                    operation_output = found->second;
                    return true;
                }
            }
            if (prior) {
                if (const auto found = prior->find(key); found != prior->end()) {
                    current.emplace(key, found->second);
                    operation_output = found->second;
                    return true;
                }
            }
            typename std::decay_t<decltype(current)>::mapped_type result;
            if (!create(result, operation_failure)) {
                return false;
            }
            current.emplace(key, result);
            operation_output = std::move(result);
            return true;
        };
        // 已复用资源也完成了一次准备。按实际已登记的资源数推进，覆盖各条提前继续的路径。
        const auto &progress = self.plan->graph.progress;
        const auto base_count = progress ? progress->completed.load(std::memory_order_relaxed) : 0;
        std::uint64_t reused_vertex_bytes = 0, reused_index_bytes = 0;
        const auto resource_count = self.plan->graph.resources.size();
        self.resources.reserve(resource_count);
        self.reusable.reserve(resource_count);
        for (const auto &definition : self.plan->graph.resources) {
            QCODEX_MEASURE_SCOPE(Render::PrepareResource);
            if (progress) {
                progress->completed.store(base_count + self.resources.size(), std::memory_order_relaxed);
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (definition.id.empty() || self.resources.contains(definition.id)) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.pass-renderer.duplicate_or_empty_pass_resource_identity")};
                return false;
            }
            std::string key;
            if (definition.immutable) {
                if (const auto found = self.plan->immutable_keys.find(&definition.value());
                    found != self.plan->immutable_keys.end()) {
                    key = found->second;
                }
            } else if (!pass_resource_key(definition, key, operation_failure, cancel)) {
                return false;
            }
            if (const auto *acceleration = std::get_if<PassAccelerationStructure>(&definition.value());
                acceleration && definition.immutable && !acceleration->updateable) {
                if (const auto *triangles = std::get_if<std::vector<PassRayTriangles>>(&acceleration->geometry)) {
                    key = "static-blas/1";
                    for (const auto &geometry : *triangles) {
                        Impl::Resource *vertices;
                        if (!self.resource(geometry.vertices, vertices, operation_failure)) {
                            return false;
                        }
                        Impl::Resource *indices;
                        if (!self.resource(geometry.indices, indices, operation_failure)) {
                            return false;
                        }
                        if (!vertices->buffer || !indices->buffer || !vertices->immutable || !indices->immutable) {
                            operation_failure = diagnostics::Failure{
                                "invalid_render_input", "Immutable BLAS requires immutable geometry"};
                            return false;
                        }
                        key += "/" + std::to_string(reinterpret_cast<std::uintptr_t>(vertices->buffer->handle())) +
                            "/" + std::to_string(reinterpret_cast<std::uintptr_t>(indices->buffer->handle())) + "/" +
                            std::to_string(geometry.vertex_stride) + "/" + std::to_string(geometry.vertex_count) + "/" +
                            std::to_string(geometry.triangle_count) + "/" + std::to_string(geometry.opaque);
                    }
                }
            }
            if (!key.empty()) {
                auto found = self.reusable.find(key);
                if (found != self.reusable.end()) {
                    self.resources.emplace(definition.id, found->second);
                    continue;
                }
                if (self.plan->graph.device_programs &&
                    (definition.immutable || std::holds_alternative<VkSamplerCreateInfo>(definition.value()))) {
                    if (auto allocation = self.plan->graph.device_programs->reuse_resource(key)) {
                        ++self.uploads.device_reuses;
                        if (const auto *buffer = std::get_if<PassBuffer>(&definition.value());
                            buffer && buffer->source) {
                            if (buffer->usage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) {
                                reused_index_bytes += buffer->size;
                            }
                            if (buffer->usage & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) {
                                reused_vertex_bytes += buffer->size;
                            }
                        }
                        auto shared = std::make_shared<Impl::Resource>();
                        shared->image = allocation->image;
                        shared->buffer = allocation->buffer;
                        shared->sampler = allocation->sampler;
                        shared->acceleration = allocation->acceleration;
                        shared->immutable = true;
                        shared->uploaded = true;
                        shared->acceleration_built = bool(shared->acceleration);
                        shared->acceleration_dirty = false;
                        shared->source = definition.shared_value();
                        shared->state = {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                            VK_ACCESS_MEMORY_READ_BIT,
                            shared->image ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED};
                        if (shared->image &&
                            (shared->image->description().aspect &
                                (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) ==
                                (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) {
                            shared->sampled_depth = std::make_unique<vulkan::ImageView>(shared->image,
                                VK_IMAGE_VIEW_TYPE_2D,
                                VkImageSubresourceRange{
                                    VK_IMAGE_ASPECT_DEPTH_BIT, 0, shared->image->description().mip_levels, 0, 1});
                        }
                        shared->shared_allocation = std::move(allocation);
                        self.resources.emplace(definition.id, shared);
                        self.reusable.emplace(std::move(key), std::move(shared));
                        continue;
                    }
                }
                // 展示中的旧候选可能仍在队列上。只有同一新视图的多个帧槽可共用可变历史。
                const bool shareable =
                    definition.immutable || std::holds_alternative<VkSamplerCreateInfo>(definition.value());
                const auto *prior_resource = definition.lifetime == ResourceLifetime::view_history
                    ? same_view
                    : (shareable ? previous : nullptr);
                if (prior_resource) {
                    const auto saved = prior_resource->impl->reusable.find(key);
                    if (saved != prior_resource->impl->reusable.end()) {
                        self.resources.emplace(definition.id, saved->second);
                        self.reusable.emplace(std::move(key), saved->second);
                        continue;
                    }
                }
                if (programs &&
                    (definition.immutable || std::holds_alternative<VkSamplerCreateInfo>(definition.value()))) {
                    const auto saved = programs->impl->reusable.find(key);
                    if (saved != programs->impl->reusable.end()) {
                        self.resources.emplace(definition.id, saved->second);
                        self.reusable.emplace(std::move(key), saved->second);
                        continue;
                    }
                }
            }
            auto owner = std::make_shared<Impl::Resource>();
            auto &value = *owner;
            value.immutable = definition.immutable || std::holds_alternative<VkSamplerCreateInfo>(definition.value());
            if (const auto *buffer = std::get_if<PassBuffer>(&definition.value())) {
                std::size_t initialized;
                if (!buffer->initial_size(initialized, operation_failure)) {
                    return false;
                }
                if (!buffer->size) {
                    operation_failure = {"invalid_render_input", "Pass buffer has zero size: " + definition.id};
                    return false;
                }
                if (initialized > buffer->size) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message(
                            "message.pass-renderer.pass_buffer_initial_data_exceeds_its_allocation")};
                    return false;
                }
                // Static geometry/storage use device-local allocations. Preserve
                // byte-granular host inputs and mutable per-frame writes.
                const bool staged =
                    (definition.immutable || !buffer->host_visible) && initialized && initialized % 4 == 0;
                if (!buffer->host_visible && initialized && !staged) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message(
                            "message.pass-renderer.device_buffer_initial_data_must_be_word_aligned")};
                    return false;
                }
                value.buffer = std::make_unique<vulkan::Buffer>(self.context,
                    buffer->size,
                    buffer->usage | (staged ? VK_BUFFER_USAGE_TRANSFER_DST_BIT : 0),
                    staged || !buffer->host_visible ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT : host,
                    std::shared_ptr<const void>{},
                    buffer->external_shared);
                if (staged) {
                    value.source = definition.shared_value();
                    value.uploaded = false;
                    for (std::size_t offset = 0; offset < initialized; offset += self.staging->maximum_chunk()) {
                        Impl::Copy copy;
                        copy.offset = offset;
                        copy.bytes = (std::min)(self.staging->maximum_chunk(), initialized - offset);
                        value.copies.push_back(copy);
                    }
                } else if (initialized) {
                    if (buffer->source) {
                        std::vector<std::byte> chunk((std::min)(initialized, self.staging->maximum_chunk()));
                        for (std::size_t at = 0; at < initialized; at += chunk.size()) {
                            auto next = std::span(chunk).first((std::min)(chunk.size(), initialized - at));
                            if (!buffer->read_initial(at, next, operation_failure, cancel)) {
                                return false;
                            }

                            value.buffer->write(next, at);
                        }
                    } else {
                        value.buffer->write(buffer->initial);
                        if (!value.immutable) {
                            value.host_value = buffer->initial;
                            value.host_value_valid = true;
                        }
                    }
                    value.state = {VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED};
                }
            } else if (const auto *image = std::get_if<PassImage>(&definition.value())) {
                auto description = image->description;
                if (description.array_layers > self.context->info().limits.maxImageArrayLayers) {
                    operation_failure = {
                        "unsupported_format", "Image array exceeds device layer limit for " + definition.id};
                    return false;
                }
                const auto required = image->required_features;
                if (required && (self.context->optimal_format_features(description.format) & required) != required) {
                    operation_failure = {"unsupported_format", "Missing image format features for " + definition.id};
                    return false;
                }
                if (definition.lifetime == ResourceLifetime::history ||
                    definition.lifetime == ResourceLifetime::view_history) {
                    description.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
                }
                value.image = std::make_shared<vulkan::Image>(self.context, description);
                if ((image->description.aspect & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) ==
                    (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) {
                    value.sampled_depth = std::make_unique<vulkan::ImageView>(value.image,
                        VK_IMAGE_VIEW_TYPE_2D,
                        VkImageSubresourceRange{VK_IMAGE_ASPECT_DEPTH_BIT, 0, image->description.mip_levels, 0, 1});
                }
                value.source = definition.shared_value();
                for (std::size_t index = 0; index < image->uploads.size(); ++index) {
                    const auto &upload = image->uploads[index];
                    const auto &d = image->description;
                    const auto width = (std::max)(d.size.width >> upload.mip, 1u);
                    const auto height = (std::max)(d.size.height >> upload.mip, 1u);
                    const auto depth = (std::max)(d.depth >> upload.mip, 1u);
                    const std::uint32_t block =
                        d.format >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && d.format <= VK_FORMAT_BC7_SRGB_BLOCK ? 4 : 1;
                    const auto rows = (height + block - 1) / block;
                    const auto total_rows = std::size_t(rows) * depth * upload.layer_count;
                    if (!total_rows || upload.bytes().size() % total_rows) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            qcodex::localization::message(
                                "message.pass-renderer.image_upload_has_inconsistent_row_storage")};
                        return false;
                    }
                    const auto row_bytes = upload.bytes().size() / total_rows;
                    if (!row_bytes || row_bytes > self.staging->maximum_chunk()) {
                        operation_failure = diagnostics::Failure{"staging_window_exceeded",
                            qcodex::localization::message(
                                "message.pass-renderer.image_upload_row_exceeds_native_staging_chunk_size")};
                        return false;
                    }
                    const auto chunk_rows = static_cast<std::uint32_t>(
                        (std::min)(std::size_t(rows), self.staging->maximum_chunk() / row_bytes));
                    for (std::uint32_t layer = 0; layer < upload.layer_count; ++layer) {
                        for (std::uint32_t z = 0; z < depth; ++z) {
                            for (std::uint32_t y = 0; y < rows; y += chunk_rows) {
                                Impl::Copy copy;
                                copy.upload = index;
                                copy.offset = ((std::size_t(layer) * depth + z) * rows + y) * row_bytes;
                                copy.bytes = (std::min)(chunk_rows, rows - y) * row_bytes;
                                copy.region.imageSubresource = {d.aspect, upload.mip, upload.first_layer + layer, 1};
                                copy.region.imageOffset = {
                                    0, static_cast<std::int32_t>(y * block), static_cast<std::int32_t>(z)};
                                copy.region.imageExtent = {
                                    width, (std::min)((std::min)(chunk_rows, rows - y) * block, height - y * block), 1};
                                value.copies.push_back(copy);
                            }
                        }
                    }
                }
                value.uploaded = value.copies.empty();
            } else if (const auto *acceleration = std::get_if<PassAccelerationStructure>(&definition.value())) {
                if (!self.context->info().rays.ray_query) {
                    operation_failure = diagnostics::Failure{
                        "ray_tracing_unavailable", "Vulkan ray query is unavailable on this device"};
                    return false;
                }
                std::vector<std::uint32_t> counts;
                auto type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
                if (const auto *triangles = std::get_if<std::vector<PassRayTriangles>>(&acceleration->geometry)) {
                    for (const auto &input : *triangles) {
                        Impl::Resource *vertices;
                        if (!self.resource(input.vertices, vertices, operation_failure)) {
                            return false;
                        }
                        Impl::Resource *indices;
                        if (!self.resource(input.indices, indices, operation_failure)) {
                            return false;
                        }
                        const auto usage = VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
                        if (!vertices->buffer || !indices->buffer || !input.vertex_count || !input.triangle_count ||
                            input.vertex_stride < 12 || (vertices->buffer->usage() & usage) != usage ||
                            (indices->buffer->usage() & usage) != usage ||
                            input.vertex_count > vertices->buffer->size() / input.vertex_stride ||
                            std::uint64_t(input.triangle_count) * 12 > indices->buffer->size()) {
                            operation_failure = diagnostics::Failure{"invalid_render_input",
                                "Ray triangles require valid addressable vertex and uint32 index buffers"};
                            return false;
                        }
                        VkAccelerationStructureGeometryKHR native{
                            VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
                        native.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
                        native.flags = input.opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : 0;
                        auto &t = native.geometry.triangles;
                        t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
                        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
                        t.vertexData.deviceAddress = vertices->buffer->device_address();
                        t.vertexStride = input.vertex_stride;
                        t.maxVertex = input.vertex_count - 1;
                        t.indexType = VK_INDEX_TYPE_UINT32;
                        t.indexData.deviceAddress = indices->buffer->device_address();
                        value.ray_geometry.push_back(native);
                        counts.push_back(input.triangle_count);
                        value.ray_ranges.push_back({input.triangle_count, 0, 0, 0});
                        value.ray_inputs.push_back(input.vertices);
                        value.ray_inputs.push_back(input.indices);
                    }
                } else {
                    type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
                    const auto &instances = std::get<std::vector<PassRayInstance>>(acceleration->geometry);
                    if (instances.empty() || instances.size() > self.context->info().rays.limits.maxInstanceCount) {
                        operation_failure =
                            diagnostics::Failure{"invalid_render_input", "Ray instance count is invalid"};
                        return false;
                    }
                    std::vector<VkAccelerationStructureInstanceKHR> native;
                    native.reserve(instances.size());
                    for (const auto &input : instances) {
                        Impl::Resource *bottom;
                        if (!self.resource(input.bottom_level, bottom, operation_failure)) {
                            return false;
                        }
                        if (!bottom->acceleration || input.material > 0xffffffu) {
                            operation_failure = diagnostics::Failure{"invalid_render_input",
                                "Ray instance has no bottom level structure or exceeds the material identity range"};
                            return false;
                        }
                        VkAccelerationStructureInstanceKHR instance{};
                        for (std::size_t r = 0; r < 3; ++r) {
                            for (std::size_t c = 0; c < 4; ++c) {
                                instance.transform.matrix[r][c] = input.transform[c * 4 + r];
                            }
                        }
                        instance.instanceCustomIndex = input.material;
                        instance.mask = input.mask;
                        instance.flags = input.flags;
                        instance.accelerationStructureReference = bottom->acceleration->device_address();
                        native.push_back(instance);
                        value.ray_inputs.push_back(input.bottom_level);
                    }
                    value.ray_instances = std::make_unique<vulkan::Buffer>(self.context,
                        native.size() * sizeof(native.front()),
                        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR |
                            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                        host);
                    value.ray_instances->write(std::as_bytes(std::span(native)));
                    value.ray_values = std::move(native);
                    value.ray_placements = instances;
                    VkAccelerationStructureGeometryKHR geometry{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR};
                    geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
                    geometry.geometry.instances.sType =
                        VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
                    geometry.geometry.instances.data.deviceAddress = value.ray_instances->device_address();
                    value.ray_geometry.push_back(geometry);
                    counts.push_back(static_cast<std::uint32_t>(instances.size()));
                    value.ray_ranges.push_back({counts.back(), 0, 0, 0});
                }
                std::unique_ptr<qcodex::vulkan::AccelerationStructure> structure;
                if (!vulkan::AccelerationStructure::open(self.context,
                        type,
                        value.ray_geometry,
                        counts,
                        acceleration->updateable,
                        structure,
                        operation_failure)) {
                    return false;
                }
                value.acceleration = std::move(structure);
            } else {
                const auto &sampler = std::get<VkSamplerCreateInfo>(definition.value());
                const auto &info = self.context->info();
                if (sampler.anisotropyEnable &&
                    (!info.features.samplerAnisotropy ||
                        !(sampler.maxAnisotropy >= 1.f && sampler.maxAnisotropy <= info.limits.maxSamplerAnisotropy))) {
                    operation_failure = {"unsupported_sampler", "Requested anisotropic filtering is unavailable"};
                    return false;
                }
                value.sampler = std::make_unique<vulkan::Sampler>(self.context, sampler);
            }
            for (const auto &input : value.ray_inputs) {
                value.ray_dependencies.push_back(self.resources.at(input));
            }
            self.resources.emplace(definition.id, owner);
            if (value.buffer) {
                self.context->name_object(VK_OBJECT_TYPE_BUFFER,
                    reinterpret_cast<std::uint64_t>(value.buffer->handle()),
                    definition.id.c_str());
            }
            if (value.image) {
                self.context->name_object(VK_OBJECT_TYPE_IMAGE,
                    reinterpret_cast<std::uint64_t>(value.image->handle()),
                    definition.id.c_str());
            }
            if (value.sampler) {
                self.context->name_object(VK_OBJECT_TYPE_SAMPLER,
                    reinterpret_cast<std::uint64_t>(value.sampler->handle()),
                    definition.id.c_str());
            }
            if (!key.empty()) {
                self.reusable.emplace(std::move(key), std::move(owner));
            }
        }
        if (progress) {
            progress->completed.store(base_count + self.resources.size(), std::memory_order_relaxed);
        }
        // Keep only static BLAS whose exact input allocations remain in this scene.
        // A technique switch can then reuse them without retaining an old scene or
        // sharing mutable view targets and descriptors.
        if (previous) {
            std::set<const Impl::Resource *> retained;
            for (const auto &[id, value] : self.resources) {
                retained.insert(value.get());
            }
            for (const auto &[saved, resource] : previous->impl->reusable) {
                if (resource->immutable && resource->acceleration &&
                    std::ranges::all_of(resource->ray_dependencies, [&](const auto &input) {
                    return retained.contains(input.get());
                })) {
                    self.reusable.emplace(saved, resource);
                }
            }
        }
        std::unordered_map<const Impl::Resource *, std::size_t> upload_resources;
        upload_resources.reserve(self.resources.size());
        for (const auto &definition : self.plan->graph.resources) {
            const auto &id = definition.id;
            const auto &resource = self.resources.at(id);
            if (!resource->uploaded &&
                upload_resources.try_emplace(resource.get(), self.pending_uploads.size()).second) {
                self.pending_uploads.emplace_back(id, resource);
                for (const auto &copy : resource->copies) {
                    self.uploads.planned_bytes += copy.bytes;
                }
            }
        }
        QCODEX_MEASURE_COUNT(Render::ReusedVertexBytes, reused_vertex_bytes);
        QCODEX_MEASURE_COUNT(Render::ReusedIndexBytes, reused_index_bytes);
        QCODEX_MEASURE_COUNT(Render::PreparedResources, self.resources.size());
        const auto resources_ready = std::chrono::steady_clock::now();
        self.preparation_stats.resources_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(resources_ready - started).count();
        std::unordered_map<Impl::Resource *, std::uint32_t> graph_producers;
        std::unordered_map<Impl::Resource *, std::size_t> input_indices;
        std::vector<std::shared_ptr<Impl::Resource>> allocations;
        allocations.reserve(self.plan->graph.resources.size());
        std::size_t shared_buffers = 0, shared_images = 0, shared_mutable = 0, shared_history = 0;
        for (const auto &definition : self.plan->graph.resources) {
            auto *resource = allocations.emplace_back(self.resources.at(definition.id)).get();
            if (same_view) {
                const auto &other = *same_view->impl->resources.at(definition.id);
                const bool buffer = resource->buffer && resource->buffer == other.buffer;
                const bool image = resource->image && resource->image == other.image;
                shared_buffers += definition.immutable && buffer;
                shared_images += definition.immutable && image;
                shared_mutable +=
                    !definition.immutable && definition.lifetime != ResourceLifetime::view_history && (buffer || image);
                shared_history += definition.lifetime == ResourceLifetime::view_history && (buffer || image);
            }
            const auto [it, inserted] = input_indices.emplace(resource, self.initial_inputs.size());
            if (!inserted) {
                continue;
            }
            self.inputs.push_back(resource);
            bool initialized = false;
            if (const auto *buffer = std::get_if<PassBuffer>(&definition.value())) {
                initialized = buffer->source || !buffer->initial.empty();
                if (!initialized && buffer->host_visible) {
                    // 静态图允许外部输入，实际读取前仍须确认本槽已有写入。
                    self.host_inputs.emplace_back(it->second, resource);
                    initialized = true;
                }
                if (!initialized &&
                    (definition.lifetime == ResourceLifetime::history ||
                        definition.lifetime == ResourceLifetime::view_history) &&
                    (buffer->usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT)) {
                    self.history_buffers.push_back(resource);
                    initialized = true;
                }
            } else if (const auto *image = std::get_if<PassImage>(&definition.value())) {
                initialized = !image->uploads.empty();
                if (!initialized &&
                    (definition.lifetime == ResourceLifetime::history ||
                        definition.lifetime == ResourceLifetime::view_history)) {
                    self.history_images.push_back(resource);
                    initialized = true;
                }
            }
            self.initial_inputs.push_back(initialized);
        }
        self.active_inputs = self.initial_inputs;
        for (const auto &[id, resource] : self.resources) {
            if (resource->acceleration) {
                self.acceleration_resources.push_back(resource.get());
            }
        }
        std::ranges::sort(self.acceleration_resources, std::less<>{});
        self.acceleration_resources.erase(
            std::unique(self.acceleration_resources.begin(), self.acceleration_resources.end()),
            self.acceleration_resources.end());
        if (self.plan->graph.device_programs) {
            self.upload_keys.resize(self.pending_uploads.size());
            for (const auto &[key, resource] : self.reusable) {
                if (resource->immutable && !resource->shared_allocation &&
                    (!resource->image ||
                        !(resource->image->description().usage &
                            ~(VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)))) {
                    if (resource->uploaded) {
                        self.pending_publications.emplace_back(&key, resource.get());
                    } else {
                        self.upload_keys.at(upload_resources.at(resource.get())) = &key;
                    }
                }
            }
        }
        QCODEX_MEASURE_COUNT(Render::SharedPlanSlots, same_view != nullptr);
        QCODEX_MEASURE_COUNT(Render::SharedImmutableBuffers, shared_buffers);
        QCODEX_MEASURE_COUNT(Render::SharedImmutableImages, shared_images);
        QCODEX_MEASURE_COUNT(Render::SharedViewHistory, shared_history);
        QCODEX_MEASURE_COUNT(Render::SharedMutableTargets, shared_mutable);
        std::size_t access_bytes = 0, shared_accesses = 0, descriptor_bytes = 0;
        std::vector<Impl::Access> pending, accesses;
        self.prepared.reserve(self.plan->graph.passes.size());
        for (const auto &definition : self.plan->graph.passes) {
            QCODEX_MEASURE_SCOPE(Render::PreparePass);
            const auto &step = self.plan->steps[self.prepared.size()];
            pending.clear();
            accesses.clear();
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            Impl::Prepared value;
            value.name = definition.name;
            const Impl::Prepared *prior = nullptr;
            if (previous) {
                const auto found = previous->impl->named_passes.find(definition.name);
                if (found != previous->impl->named_passes.end()) {
                    prior = &previous->impl->prepared.at(found->second);
                }
            }
            std::vector<shader::SharedArtifact> artifacts;
            if (const auto *build = std::get_if<PassAccelerationBuild>(&definition.value)) {
                Impl::Resource *target;
                if (!self.resource(build->destination, target, operation_failure)) {
                    return false;
                }
                if (!target->acceleration) {
                    operation_failure = diagnostics::Failure{
                        "invalid_render_input", "Acceleration build destination is not an acceleration structure"};
                    return false;
                }
                value.destination = target;
                pending.push_back({&build->destination,
                    VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                    VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
                    VK_IMAGE_LAYOUT_UNDEFINED});
                for (const auto &input : target->ray_inputs) {
                    Impl::Resource *source;
                    if (!self.resource(input, source, operation_failure)) {
                        return false;
                    }
                    pending.push_back({&input,
                        VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                        VkAccessFlags(source->acceleration ? VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR
                                                           : VK_ACCESS_SHADER_READ_BIT),
                        VK_IMAGE_LAYOUT_UNDEFINED});
                }
            } else if (const auto *compute = std::get_if<PassCompute>(&definition.value)) {
                artifacts.push_back(step.first);
                std::string read_3;
                if (!program_identity(artifacts, read_3, operation_failure)) {
                    return false;
                }
                std::shared_ptr<Program> read_4;
                if (!acquire(self.programs,
                        previous ? &previous->impl->programs : nullptr,
                        programs ? &programs->impl->programs : nullptr,
                        std::move(read_3),
                        [&](std::shared_ptr<Program> &output, diagnostics::Failure &failure) {
                    if (self.plan->graph.device_programs) {
                        return self.plan->graph.device_programs->program(artifacts, output, failure, cancel);
                    }
                    return Program::open(self.context, std::move(artifacts), output, failure);
                },
                        read_4,
                        operation_failure)) {
                    return false;
                }
                value.program = std::move(read_4);
                if (!self.bind_resources(value, step.bindings, allocations, pending, prior, operation_failure)) {
                    return false;
                }

                std::shared_ptr<ComputePipeline> read_5;
                if (!acquire(self.computes,
                        previous ? &previous->impl->computes : nullptr,
                        programs ? &programs->impl->computes : nullptr,
                        std::string(value.program->key()),
                        [&](std::shared_ptr<ComputePipeline> &output, diagnostics::Failure &failure) {
                    if (self.plan->graph.device_programs) {
                        return self.plan->graph.device_programs->compute(value.program, output, failure, cancel);
                    }
                    return ComputePipeline::open(value.program, output, failure);
                },
                        read_5,
                        operation_failure)) {
                    return false;
                }
                value.compute = std::move(read_5);
                if (compute->indirect) {
                    Impl::Resource *arguments;
                    if (!self.resource(compute->indirect->first, arguments, operation_failure)) {
                        return false;
                    }
                    const auto offset = compute->indirect->second;
                    value.indirect = arguments;
                    if (!arguments->buffer || !(arguments->buffer->usage() & VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT) ||
                        offset % 4 || offset > arguments->buffer->size() ||
                        arguments->buffer->size() - offset < sizeof(VkDispatchIndirectCommand)) {
                        operation_failure = diagnostics::Failure{
                            "invalid_render_input", "Invalid indirect dispatch buffer range or usage"};
                        return false;
                    }
                    pending.push_back({&compute->indirect->first,
                        VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                        VK_ACCESS_INDIRECT_COMMAND_READ_BIT,
                        VK_IMAGE_LAYOUT_UNDEFINED});
                }
            } else if (const auto *fill = std::get_if<PassBufferFill>(&definition.value)) {
                Impl::Resource *destination;
                if (!self.resource(fill->destination, destination, operation_failure)) {
                    return false;
                }
                const auto &buffer = destination->buffer;
                value.destination = destination;
                if (!buffer || buffer->size() % 4 || !(buffer->usage() & VK_BUFFER_USAGE_TRANSFER_DST_BIT) ||
                    destination->immutable) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message("message.pass-renderer.invalid_buffer_fill_destination")};
                    return false;
                }
                pending.push_back({&fill->destination,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_UNDEFINED});

            } else if (const auto *clear = std::get_if<PassImageClear>(&definition.value)) {
                Impl::Resource *destination;
                if (!self.resource(clear->destination, destination, operation_failure)) {
                    return false;
                }
                const auto &image = destination->image;
                value.destination = destination;
                const bool depth = image &&
                    (image->description().aspect == VK_IMAGE_ASPECT_DEPTH_BIT ||
                        image->description().aspect == (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT));
                if (!image ||
                    (depth ? !(clear->value[0] >= 0 && clear->value[0] <= 1)
                           : image->description().aspect != VK_IMAGE_ASPECT_COLOR_BIT) ||
                    image->description().samples != VK_SAMPLE_COUNT_1_BIT ||
                    !(image->description().usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) || destination->immutable) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message("message.pass-renderer.invalid_image_clear_destination")};
                    return false;
                }
                pending.push_back({&clear->destination,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL});

            } else if (const auto *copied = std::get_if<PassImageCopy>(&definition.value)) {
                Impl::Resource *read_17;
                if (!self.resource(copied->source, read_17, operation_failure)) {
                    return false;
                }
                const auto &a = (*read_17).image;
                Impl::Resource *read_18;
                if (!self.resource(copied->destination, read_18, operation_failure)) {
                    return false;
                }
                const auto &b = (*read_18).image;
                value.source = read_17;
                value.destination = read_18;
                if (!a || !b || a == b) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message("message.pass-renderer.image_snapshot_needs_distinct_images")};
                    return false;
                }
                const auto &s = a->description();
                const auto &d = b->description();
                const auto mip = copied->destination_mip;
                if (mip >= d.mip_levels || mip >= 32 || s.format != d.format || s.type != d.type ||
                    s.size.width != std::max(1u, d.size.width >> mip) ||
                    s.size.height != std::max(1u, d.size.height >> mip) || s.depth != std::max(1u, d.depth >> mip) ||
                    s.array_layers != d.array_layers || s.aspect != VK_IMAGE_ASPECT_COLOR_BIT || d.aspect != s.aspect ||
                    s.mip_levels != 1 || s.samples != VK_SAMPLE_COUNT_1_BIT || d.samples != VK_SAMPLE_COUNT_1_BIT ||
                    !(s.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) || !(d.usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message("message.pass-renderer.image_snapshot_descriptions_disagree")};
                    return false;
                }
                pending.push_back({&copied->source,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL});
                pending.push_back({&copied->destination,
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL});
            } else {
                const auto &graphics = std::get<PassGraphics>(definition.value);
                artifacts.push_back(step.first);
                if (step.fragment) {
                    artifacts.push_back(step.fragment);
                }
                std::string read_21;
                if (!program_identity(artifacts, read_21, operation_failure)) {
                    return false;
                }
                std::shared_ptr<Program> read_22;
                if (!acquire(self.programs,
                        previous ? &previous->impl->programs : nullptr,
                        programs ? &programs->impl->programs : nullptr,
                        std::move(read_21),
                        [&](std::shared_ptr<Program> &output, diagnostics::Failure &failure) {
                    if (self.plan->graph.device_programs) {
                        return self.plan->graph.device_programs->program(artifacts, output, failure, cancel);
                    }
                    return Program::open(self.context, std::move(artifacts), output, failure);
                },
                        read_22,
                        operation_failure)) {
                    return false;
                }
                value.program = std::move(read_22);
                if (!self.bind_resources(value, step.bindings, allocations, pending, prior, operation_failure)) {
                    return false;
                }

                std::string read_23;
                if (!graphics_pipeline_key(*value.program, graphics.state, read_23, operation_failure)) {
                    return false;
                }
                std::shared_ptr<GraphicsPipeline> read_24;
                if (!acquire(self.graphics,
                        previous ? &previous->impl->graphics : nullptr,
                        programs ? &programs->impl->graphics : nullptr,
                        std::move(read_23),
                        [&](std::shared_ptr<GraphicsPipeline> &output, diagnostics::Failure &failure) {
                    if (self.plan->graph.device_programs) {
                        return self.plan->graph.device_programs->graphics(
                            value.program, graphics.state, output, failure, cancel);
                    }
                    return GraphicsPipeline::open(value.program, graphics.state, output, failure);
                },
                        read_24,
                        operation_failure)) {
                    return false;
                }
                value.graphics = std::move(read_24);
                if (graphics.colors.size() != graphics.state.colors.size()) {
                    operation_failure = diagnostics::Failure{
                        "invalid_render_input", "Graph attachment count disagrees with its pipeline"};
                    return false;
                }
                for (std::size_t n = 0; n < graphics.colors.size(); ++n) {
                    const auto &color = graphics.colors[n];
                    Impl::Resource *target;
                    if (!self.resource(color.image, target, operation_failure)) {
                        return false;
                    }
                    if (!target->image || n >= graphics.state.colors.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_render_input", "Missing graph color attachment"};
                        return false;
                    }
                    const auto &image = target->image->description();
                    if (!(image.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
                        image.format != graphics.state.colors[n].format || image.samples != graphics.state.samples ||
                        image.size.width != graphics.extent.width || image.size.height != graphics.extent.height) {
                        operation_failure = diagnostics::Failure{
                            "invalid_render_input", "Graph color attachment disagrees with its pass"};
                        return false;
                    }
                    pending.push_back({&color.image,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VkAccessFlags(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                            (color.load == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT : 0)),
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        true});
                    pending.back().discard = color.store != VK_ATTACHMENT_STORE_OP_STORE;
                    VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
                    attachment.imageView = target->image->view();
                    attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                    attachment.loadOp = color.load;
                    attachment.storeOp = color.store;
                    attachment.clearValue.color = color.clear;
                    if (!color.resolve_image.empty()) {
                        Impl::Resource *resolve;
                        if (!self.resource(color.resolve_image, resolve, operation_failure)) {
                            return false;
                        }
                        if (!resolve->image || resolve->image->description().format != image.format ||
                            resolve->image->description().samples != VK_SAMPLE_COUNT_1_BIT ||
                            image.samples == VK_SAMPLE_COUNT_1_BIT ||
                            !(resolve->image->description().usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) ||
                            resolve->image->size().width != image.size.width ||
                            resolve->image->size().height != image.size.height) {
                            operation_failure = diagnostics::Failure{
                                "invalid_render_input", "Graph resolve attachment is incompatible"};
                            return false;
                        }
                        attachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
                        attachment.resolveImageView = resolve->image->view();
                        attachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                        pending.push_back({&color.resolve_image,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            true});
                    }
                    value.colors.push_back(attachment);
                }
                if (graphics.depth) {
                    Impl::Resource *depth;
                    if (!self.resource(graphics.depth->image, depth, operation_failure)) {
                        return false;
                    }
                    if (!depth->image ||
                        !(depth->image->description().usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ||
                        depth->image->description().format != graphics.state.depth_format ||
                        depth->image->description().samples != graphics.state.samples ||
                        depth->image->size().width != graphics.extent.width ||
                        depth->image->size().height != graphics.extent.height) {
                        operation_failure =
                            diagnostics::Failure{"invalid_render_input", "Graph depth attachment is incompatible"};
                        return false;
                    }
                    value.depth.imageView = depth->image->view();
                    value.depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
                    value.depth.loadOp = graphics.depth->load;
                    value.depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                    value.depth.clearValue.depthStencil.depth = graphics.depth->clear;
                    pending.push_back({&graphics.depth->image,
                        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                        VkAccessFlags(VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                            (graphics.depth->load == VK_ATTACHMENT_LOAD_OP_LOAD
                                    ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT
                                    : 0)),
                        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                        true});
                }
                for (const auto &draw : graphics.draws) {
                    Impl::Prepared::DrawBuffers buffers;
                    if (draw.uploaded_instances) {
                        const auto &[name, stride] = *draw.uploaded_instances;
                        if (!self.resource(name, buffers.instances, operation_failure)) {
                            return false;
                        }
                        auto &input = *buffers.instances;
                        input.instance_upload = true;
                        if (!input.buffer || input.immutable || !stride || draw.first_instance || draw.visibility_key ||
                            input.buffer->size() != std::uint64_t(draw.instances) * stride) {
                            operation_failure = {"invalid_render_input", "Invalid dynamic instance buffer or range"};
                            return false;
                        }
                    }
                    for (const auto &[binding, resource] : draw.vertex_buffers) {
                        Impl::Resource *vertex;
                        if (!self.resource(resource, vertex, operation_failure)) {
                            return false;
                        }
                        if (!vertex->buffer || !(vertex->buffer->usage() & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
                            operation_failure = diagnostics::Failure{
                                "invalid_render_input", "Graph vertex input is not a vertex buffer"};
                            return false;
                        }
                        buffers.vertices.emplace_back(binding, vertex->buffer->handle());
                        pending.push_back({&resource,
                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                            VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
                            VK_IMAGE_LAYOUT_UNDEFINED});
                    }
                    if (!draw.index_buffer.empty()) {
                        Impl::Resource *indices;
                        if (!self.resource(draw.index_buffer, indices, operation_failure)) {
                            return false;
                        }
                        if (!indices->buffer || !(indices->buffer->usage() & VK_BUFFER_USAGE_INDEX_BUFFER_BIT)) {
                            operation_failure = diagnostics::Failure{
                                "invalid_render_input", "Graph index input is not an index buffer"};
                            return false;
                        }
                        buffers.indices = indices->buffer->handle();
                        pending.push_back({&draw.index_buffer,
                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                            VK_ACCESS_INDEX_READ_BIT,
                            VK_IMAGE_LAYOUT_UNDEFINED});
                    }
                    value.draws.push_back(std::move(buffers));
                }
            }
            for (auto &access : pending) {
                Impl::Resource *allocation;
                if (!self.resource(*access.id, allocation, operation_failure)) {
                    return false;
                }
                access.input_index = input_indices.at(allocation);
                const auto existing = std::ranges::find(accesses, access.input_index, &Impl::Access::input_index);
                if (existing == accesses.end()) {
                    accesses.push_back(std::move(access));
                } else {
                    if (existing->layout != access.layout) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            "A pass requires incompatible simultaneous image layouts: " + definition.name};
                        return false;
                    }
                    if (existing->attachment || access.attachment) {
                        operation_failure = {"invalid_render_input",
                            "Overlapping graph attachment: " + *access.id + " in " + definition.name};
                        return false;
                    }
                    existing->access |= access.access;
                    existing->stages |= access.stages;
                }
            }
            const auto *peer = same_view ? &same_view->impl->prepared[self.prepared.size()] : nullptr;
            if (peer && *peer->access == accesses) {
                value.access = peer->access;
                shared_accesses += accesses.size();
            } else {
                value.access = std::make_shared<const std::vector<Impl::Access>>(accesses);
                access_bytes += value.access->capacity() * sizeof(Impl::Access);
            }
            descriptor_bytes += value.descriptors.capacity() * sizeof(Impl::DescriptorInput);
            for (const auto &access : accesses) {
                auto *allocation = self.inputs[access.input_index];
                const auto producer = graph_producers.find(allocation);
                if (!access.attachment && producer != graph_producers.end()) {
                    if (std::ranges::find(value.producers, producer->second) == value.producers.end()) {
                        value.producers.push_back(producer->second);
                    }
                }
                if ((access.access & ~writes) && !self.active_inputs[access.input_index]) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        "Graph resource is read without an input or producer: " + *access.id + " in " +
                            definition.name};
                    return false;
                }
                if (access.access & writes) {
                    self.active_inputs[access.input_index] = !access.discard;
                    graph_producers[allocation] = static_cast<std::uint32_t>(self.prepared.size());
                }
            }
            self.named_passes.try_emplace(definition.name, self.prepared.size());
            self.prepared.push_back(std::move(value));
            if (progress) {
                progress->completed.fetch_add(1, std::memory_order_relaxed);
            }
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        QCODEX_MEASURE_COUNT(Render::SlotAccessBytes, access_bytes);
        QCODEX_MEASURE_COUNT(Render::SharedAccessEntries, shared_accesses);
        QCODEX_MEASURE_COUNT(Render::SlotDescriptorBytes, descriptor_bytes);
        QCODEX_MEASURE_COUNT(Render::LocalGraphicsKeys, self.graphics.size());
        QCODEX_MEASURE_COUNT(Render::PreparedPasses, self.prepared.size());
        self.preparation_stats.passes_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - resources_ready)
                .count();
        return true;
    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    PassRenderer::~PassRenderer() {
        impl->preparation.cancel();
    }
    bool PassRenderer::record_uploads(VkCommandBuffer commands,
        std::uint32_t frame_slot,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::chrono::nanoseconds recording_budget) {
        QCODEX_MEASURE_SCOPE(Render::RecordUploads);
        auto &self = *impl;
        const auto started = std::chrono::steady_clock::now();
        struct Recording {
            UploadStatistics &stats;
            std::chrono::steady_clock::time_point started;
            ~Recording() {
                ++stats.record_calls;
                stats.record_ns +=
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started)
                        .count();
            }
        } recording{self.uploads, started};
        // 帧槽已等待完成，只读取本次退休范围内的时间戳，同一查询池尾部仍可能待提交。
        if (const auto found = self.in_flight.find(frame_slot); found != self.in_flight.end()) {
            auto &flight = found->second;
            if (flight.batch->timestamps) {
                for (const auto ns : flight.batch->timestamps->nanoseconds(flight.first, flight.count)) {
                    self.uploads.gpu_ns += ns;
                    ++self.uploads.gpu_chunks;
                    if (ns > 1'000'000) {
                        self.frame_bytes = (std::max)(self.frame_bytes / 2, self.staging->maximum_chunk());
                    } else if (ns < 500'000) {
                        self.frame_bytes =
                            (std::min)(self.frame_bytes + 1024 * 1024, self.staging->maximum_chunk() * 8);
                    }
                }
            }
            for (std::uint32_t i = flight.first; i < flight.first + flight.count; ++i) {
                auto &upload = flight.batch->uploads[i];
                upload.staging.reset();
            }
            QCODEX_MEASURE_QUEUE(Render::CompletedUploadGpuNs, self.uploads.gpu_ns);
            QCODEX_MEASURE_QUEUE(Render::CompletedUploadChunks, self.uploads.gpu_chunks);
            self.in_flight.erase(found);
        }
        if (self.preparing && self.preparation.ready()) {
            auto prepared = self.preparation.get();
            if (!prepared) {
                self.preparing.reset();
                self.preparation = {};
                operation_failure = prepared.error();
                return false;
            }
            ++self.uploads.preparation_batches;
            self.uploads.preparation_queue_ns += self.preparing->queue_ns;
            self.uploads.preparation_ns += self.preparing->prepare_ns;
            self.uploads.staging_buffers += self.preparing->staging_buffers;
            if (self.ready) {
                self.staged = std::move(self.preparing);
            } else {
                self.ready = std::move(self.preparing);
            }
        }
        if (self.ready) {
            auto batch = self.ready;
            // Publish ownership before commands reference the prepared buffers.
            auto &flight = self.in_flight[frame_slot];
            flight = {batch, batch->submitted, 0};
            if (batch->timestamps && !batch->submitted) {
                batch->timestamps->reset(commands);
            }
            std::size_t uploaded_vertices = 0, uploaded_indices = 0;
            std::size_t bytes = 0;
            while (batch->submitted < batch->uploads.size()) {
                auto &upload = batch->uploads[batch->submitted];
                auto &resource = *upload.resource;
                if (bytes &&
                    (upload.copy.bytes > self.frame_bytes - bytes ||
                        std::chrono::steady_clock::now() - started >= recording_budget)) {
                    break;
                }
                if (batch->timestamps) {
                    batch->timestamps->begin(commands, batch->submitted);
                }
                if (resource.image) {
                    if (!self.image_access(commands,
                            upload.id,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_ACCESS_TRANSFER_WRITE_BIT,
                            operation_failure)) {
                        return false;
                    }

                    auto region = upload.copy.region;
                    region.bufferOffset += upload.staging_offset;
                    self.context->api().vkCmdCopyBufferToImage(commands,
                        upload.staging->buffer->handle(),
                        resource.image->handle(),
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        1,
                        &region);
                } else {
                    if (!self.buffer_access(commands,
                            upload.id,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_ACCESS_TRANSFER_WRITE_BIT,
                            operation_failure)) {
                        return false;
                    }

                    if (resource.buffer->usage() & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) {
                        uploaded_indices += upload.copy.bytes;
                    }
                    if (resource.buffer->usage() & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) {
                        uploaded_vertices += upload.copy.bytes;
                    }
                    const VkBufferCopy copy{upload.staging_offset, upload.copy.offset, upload.copy.bytes};
                    self.context->api().vkCmdCopyBuffer(
                        commands, upload.staging->buffer->handle(), resource.buffer->handle(), 1, &copy);
                }
                if (batch->timestamps) {
                    batch->timestamps->end(commands, batch->submitted);
                }
                bytes += upload.copy.bytes;
                self.uploads.bytes += upload.copy.bytes;
                ++self.uploads.chunks;
                ++batch->submitted;
                ++flight.count;
                resource.uploaded = ++resource.copied == resource.copies.size();
                if (resource.uploaded) {
                    resource.source.reset();
                }
            }
            QCODEX_MEASURE_QUEUE(Render::UploadBatchBytes, bytes);
            QCODEX_MEASURE_COUNT(Render::RecordedVertexBytes, uploaded_vertices);
            QCODEX_MEASURE_COUNT(Render::RecordedIndexBytes, uploaded_indices);
            if (batch->submitted == batch->uploads.size()) {
                self.ready.reset();
            }
        }
        if (!self.ready) {
            self.ready = std::move(self.staged);
        }
        std::size_t outstanding = 0;
        for (const auto &[slot, flight] : self.in_flight) {
            outstanding += flight.count;
        }
        if (self.ready) {
            outstanding += self.ready->uploads.size();
        }
        // 按 Upload 结构大小设置批次目标；小缓冲不再按假定 64 KiB 成本切成许多等待窗口帧的批次。
        const auto metadata_capacity = std::max<std::size_t>(1, self.staging->maximum_chunk() / sizeof(Impl::Upload));
        const auto capacity = metadata_capacity - (std::min)(metadata_capacity, outstanding);
        self.advance_uploads();
        if (self.upload_cursor == self.pending_uploads.size()) {
            operation_output = std::move(true);
            return true;
        }
        // 当前批次录制期间可准备下一批；不覆盖已准备或仍在执行的拥有者。
        if (self.preparing || self.staged || self.preparation_cursor == self.pending_uploads.size()) {
            operation_output = false;
            return true;
        }
        auto batch = std::make_shared<Impl::Batch>();
        if (!self.frame_bytes) {
            self.frame_bytes = self.staging->maximum_chunk() * 2;
        }
        const auto preparation_bytes = (std::min)(self.frame_bytes, self.staging->maximum_chunk() * 2);
        std::size_t bytes = 0;
        bool paused = false;
        std::shared_ptr<Impl::StagingBlock> allocation;
        const auto alignment =
            (std::max)(VkDeviceSize{16}, self.context->info().limits.optimalBufferCopyOffsetAlignment);
        for (std::size_t n = self.preparation_cursor; n < self.pending_uploads.size(); ++n) {
            const auto &[id, resource] = self.pending_uploads[n];
            if (resource->uploaded) {
                continue;
            }
            for (std::size_t i = resource->scheduled; i < resource->copies.size(); ++i) {
                const auto &copy = resource->copies[i];
                if (batch->uploads.size() == capacity || copy.bytes > preparation_bytes - bytes) {
                    paused = true;
                    break;
                }
                auto offset = allocation ? (allocation->bytes + alignment - 1) & ~(alignment - 1) : 0;
                if (!allocation || offset + copy.bytes > self.staging->maximum_chunk()) {
                    allocation = std::make_shared<Impl::StagingBlock>();
                    offset = 0;
                }
                auto lease = self.staging->reserve(offset + copy.bytes - allocation->bytes);
                if (!lease) {
                    if (batch->uploads.empty() && self.in_flight.empty() && !self.ready) {
                        operation_failure = {
                            "staging_window_exceeded", "Upload chunk exceeds the available staging window"};
                        return false;
                    }
                    paused = true;
                    break;
                }
                allocation->reservations->push_back(std::move(lease));
                allocation->bytes = offset + copy.bytes;
                batch->uploads.push_back({resource, id, copy, resource->source, allocation, offset});
                bytes += copy.bytes;
            }
            if (paused) {
                break;
            }
        }
        if (batch->uploads.empty()) {
            operation_output = bool(false);
            return true;
        }

        const auto preparation_queued = std::chrono::steady_clock::now();
        qcodex::jobs::TaskHandle preparation_task;
        if (diagnostics::Failure admitted_failure; !self.jobs->launch(jobs::Lane::cpu,
                [context = self.context, batch, preparation_queued](std::stop_token stop) -> tasks::Result<void> {
            try {
                QCODEX_MEASURE_SCOPE(Render::FillStaging);
                const auto started = std::chrono::steady_clock::now();
                batch->queue_ns =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(started - preparation_queued).count();
                if (context->info().timestamp_valid_bits) {
                    batch->timestamps = std::make_unique<vulkan::TimestampIntervals>(
                        context, static_cast<std::uint32_t>(batch->uploads.size()));
                }
                for (auto &upload : batch->uploads) {
                    if ((stop).stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }

                    auto &allocation = *upload.staging;
                    if (!allocation.buffer) {
                        allocation.buffer = std::make_unique<vulkan::Buffer>(
                            context, allocation.bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host, allocation.reservations);
                        ++batch->staging_buffers;
                    }
                    std::span<const std::byte> source;
                    std::vector<std::byte> generated;
                    if (const auto *buffer = std::get_if<PassBuffer>(upload.source.get())) {
                        const auto contiguous =
                            buffer->source ? buffer->source->contiguous() : std::span<const std::byte>(buffer->initial);
                        if (contiguous.empty()) {
                            generated.resize(upload.copy.bytes);
                            if (diagnostics::Failure validation_failure;
                                !buffer->read_initial(upload.copy.offset, generated, validation_failure, stop)) {
                                return validation_failure;
                            }
                            source = generated;
                        } else {
                            source = contiguous.subspan(upload.copy.offset, upload.copy.bytes);
                        }
                    } else {
                        source = std::get<PassImage>(*upload.source)
                                     .uploads.at(upload.copy.upload)
                                     .bytes()
                                     .subspan(upload.copy.offset, upload.copy.bytes);
                    }
                    allocation.buffer->write(source, upload.staging_offset);
                    upload.source.reset();
                }
                batch->prepare_ns =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started)
                        .count();
                return {};
            } catch (const vulkan::Error &error) {
                return vulkan::failure(error);
            }
        },
                preparation_task,
                admitted_failure)) {
            if (admitted_failure.code == "queue_full") {
                operation_output = bool(false);
                return true;
            }
            operation_failure = admitted_failure;
            return false;
        }
        // 后台准入成功后才提交准备进度，队列暂满时下一帧仍能重新准备同一批。
        for (const auto &upload : batch->uploads) {
            ++upload.resource->scheduled;
        }
        while (self.preparation_cursor < self.pending_uploads.size()) {
            const auto &resource = self.pending_uploads[self.preparation_cursor].second;
            if (!resource->uploaded && resource->scheduled != resource->copies.size()) {
                break;
            }
            ++self.preparation_cursor;
        }
        self.preparation = std::move(preparation_task);
        self.preparing = std::move(batch);

        operation_output = bool(false);
        return true;
    }
    void PassRenderer::cancel_upload_preparation() {
        impl->preparation.cancel();
    }
    UploadStatistics PassRenderer::upload_statistics() const {
        return impl->uploads;
    }
    bool PassRenderer::finish_immutable_uploads(VkCommandBuffer commands, diagnostics::Failure &failure) {
        for (const auto &[name, resource] : impl->resources) {
            if (!resource->immutable || !resource->uploaded) {
                continue;
            }
            if (resource->image && resource->image->description().aspect == VK_IMAGE_ASPECT_COLOR_BIT &&
                (resource->image->description().usage & VK_IMAGE_USAGE_SAMPLED_BIT)) {
                if (!impl->image_access(commands,
                        *resource,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                        VK_ACCESS_SHADER_READ_BIT,
                        failure)) {
                    return false;
                }
            } else if (resource->buffer) {
                if (!impl->buffer_access(
                        commands, *resource, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT, failure)) {
                    return false;
                }
            }
        }
        return true;
    }
    void PassRenderer::publish_shared_resources() {
        QCODEX_MEASURE_SCOPE(Render::PublishSharedResources);
        // 该入口只由提交所有者在实际 fence 退休后调用，覆盖可变与不可变 AS。
        for (auto *resource : impl->acceleration_resources) {
            resource->acceleration->retire_build();
        }
        while (impl->publication_cursor < impl->upload_keys.size()) {
            const auto index = impl->publication_cursor;
            auto *resource = impl->pending_uploads[index].second.get();
            if (!resource->uploaded) {
                break;
            }
            if (const auto *key = impl->upload_keys[index]) {
                impl->pending_publications.emplace_back(key, resource);
            }
            ++impl->publication_cursor;
        }
        std::erase_if(impl->pending_publications, [&](const auto &pending) {
            const auto &[key, resource] = pending;
            if (resource->shared_allocation) {
                return true;
            }
            if (!resource->uploaded || (resource->state.access & writes) ||
                (resource->image && resource->state.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) ||
                (resource->acceleration && (!resource->acceleration_built || resource->acceleration_dirty))) {
                return false;
            }
            auto allocation = std::make_shared<ImmutableResourceAllocation>();
            for (const auto &input : resource->ray_dependencies) {
                if (!input->shared_allocation) {
                    return false;
                }
                allocation->dependencies.push_back(input->shared_allocation);
            }
            allocation->image = resource->image;
            allocation->buffer = resource->buffer;
            allocation->sampler = resource->sampler;
            allocation->acceleration = resource->acceleration;
            resource->shared_allocation = allocation;
            impl->plan->graph.device_programs->share_resource(*key, std::move(allocation));
            return true;
        });
    }

    PassPreparationStatistics PassRenderer::preparation_statistics() const {
        return impl->preparation_stats;
    }
    bool PassRenderer::wait_upload_preparation(diagnostics::Failure &operation_failure) {
        if (impl->preparing) {
            auto operation_checked = impl->preparation.get();
            if (!operation_checked) {
                operation_failure = operation_checked.error();
                return false;
            }
        }
        return true;
    }
    bool PassRenderer::image(
        const std::string &id, const vulkan::Image *&operation_output, diagnostics::Failure &operation_failure) const {
        Impl::Resource *value;
        if (!impl->resource(id, value, operation_failure)) {
            return false;
        }
        if (!value->image) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Requested pass resource has another kind"};
            return false;
        }
        operation_output = value->image.get();
        return true;
    }
    bool PassRenderer::buffer(
        const std::string &id, const vulkan::Buffer *&operation_output, diagnostics::Failure &operation_failure) const {
        Impl::Resource *value;
        if (!impl->resource(id, value, operation_failure)) {
            return false;
        }
        if (!value->buffer) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Requested pass resource has another kind"};
            return false;
        }
        operation_output = value->buffer.get();
        return true;
    }
    bool PassRenderer::write_buffer(
        const std::string &id, std::span<const std::byte> bytes, diagnostics::Failure &operation_failure) {
        Impl::Resource *read_1;
        if (!impl->resource(id, read_1, operation_failure)) {
            return false;
        }
        auto &value = (*read_1);
        if (!value.buffer) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.pass-renderer.pass_host_write_requires_a_buffer", {id})};
            return false;
        }
        if (value.immutable) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.pass-renderer.pass_host_write_targets_immutable_inputs", {id})};
            return false;
        }
        if (bytes.size() > value.buffer->size()) {
            operation_failure = {"invalid_render_input", "Pass host write exceeds buffer size"};
            return false;
        }
        if (bytes.empty()) {
            if (value.instance_upload) {
                value.host_value.clear();
                value.host_value_valid = true;
            }
            return true;
        }
        if (value.host_value_valid && std::ranges::equal(value.host_value, bytes)) {
            return true;
        }
        QCODEX_MEASURE_COUNT(Render::HostWriteBytes, bytes.size());
        value.buffer->write(bytes);
        value.host_value.assign(bytes.begin(), bytes.end());
        value.host_value_valid = true;
        value.state = {VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED};
        return true;
    }
    bool PassRenderer::image_access(VkCommandBuffer commands,
        const std::string &id,
        VkImageLayout layout,
        VkPipelineStageFlags stages,
        VkAccessFlags access,
        diagnostics::Failure &operation_failure) {
        return impl->image_access(commands, id, layout, stages, access, operation_failure);
    }
    bool PassRenderer::buffer_access(VkCommandBuffer commands,
        const std::string &id,
        VkPipelineStageFlags stages,
        VkAccessFlags access,
        diagnostics::Failure &operation_failure) {
        return impl->buffer_access(commands, id, stages, access, operation_failure);
    }
    bool PassRenderer::external_buffer_access(
        VkCommandBuffer commands, const std::string &id, bool release, diagnostics::Failure &failure) {
        auto &self = *impl;
        const auto found = self.resources.find(id);
        if (found == self.resources.end() || !found->second->buffer) {
            failure = {"invalid_render_input", "External access requires a prepared buffer: " + id};
            return false;
        }
        auto &resource = *found->second;
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcQueueFamilyIndex = release ? self.context->queue_family() : VK_QUEUE_FAMILY_EXTERNAL;
        barrier.dstQueueFamilyIndex = release ? VK_QUEUE_FAMILY_EXTERNAL : self.context->queue_family();
        barrier.srcAccessMask = release ? (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT) : 0;
        barrier.dstAccessMask = release ? 0 : (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        barrier.buffer = resource.buffer->handle();
        barrier.size = VK_WHOLE_SIZE;
        self.context->api().vkCmdPipelineBarrier(commands,
            release ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            release ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
            0,
            0,
            nullptr,
            1,
            &barrier,
            0,
            nullptr);
        if (!release) {
            resource.state = {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED};
        }
        return true;
    }
    std::vector<std::string> PassRenderer::pass_names() const {
        std::vector<std::string> result;
        for (const auto &pass : impl->prepared) {
            result.push_back(pass.name);
        }
        return result;
    }
    void PassRenderer::watch_outputs(std::span<const std::string> ids) {
        impl->watched_outputs = std::set<std::string>(ids.begin(), ids.end());
        impl->written_outputs.clear();
    }
    bool PassRenderer::output_written(const std::string &id) const {
        return impl->written_outputs.contains(id);
    }
    bool PassRenderer::ray_visibility(const DrawVisibility &visible, diagnostics::Failure &operation_failure) {
        for (auto &[name, owner] : impl->resources) {
            auto &value = *owner;
            if (!value.ray_instances) {
                continue;
            }
            bool changed = false;
            for (std::size_t n = 0; n < value.ray_values.size(); ++n) {
                const auto &placement = value.ray_placements[n];
                const auto mask = placement.visibility_key && placement.placement_index &&
                        !visible.contains(*placement.visibility_key, *placement.placement_index)
                    ? 0u
                    : placement.mask;
                if (value.ray_values[n].mask != mask) {
                    value.ray_values[n].mask = mask;
                    changed = true;
                }
            }
            if (changed) {
                value.ray_instances->write(std::as_bytes(std::span(value.ray_values)));
                value.acceleration_dirty = true;
            }
        }
        return true;
    }
    static bool active_draw(const PassDraw &draw, const DrawVisibility &visibility) {
        return !draw.activity_key ||
            (draw.projection_index ? visibility.reference_active : visibility.active).at(*draw.activity_key);
    }

    static const std::vector<InstanceRange> *draw_ranges(const PassDraw &draw, const DrawVisibility &visibility) {
        if (draw.projection_index) {
            // 固定相机计划先于额外视图矩阵生成，不能在此时按相机剪掉屏外投射物。
            if (visibility.projections.empty() || !draw.activity_key) {
                return nullptr;
            }
            return &visibility.projections.at(*draw.projection_index).at(*draw.activity_key);
        }
        return draw.visibility_key ? &visibility.ranges.at(*draw.visibility_key) : nullptr;
    }

    bool pass_has_visible_work(const RenderPass &pass, const DrawVisibility &visibility) {
        if (!pass.activity_keys.empty() && !std::ranges::any_of(pass.activity_keys, [&](auto key) {
            return visibility.active.at(key);
        })) {
            return false;
        }
        const auto *graphics = std::get_if<PassGraphics>(&pass.value);
        if (!graphics || (graphics->depth && graphics->depth->load != VK_ATTACHMENT_LOAD_OP_LOAD) ||
            std::ranges::any_of(graphics->colors, [](const auto &color) {
            return color.load != VK_ATTACHMENT_LOAD_OP_LOAD;
        })) {
            return true;
        }
        return std::ranges::any_of(graphics->draws, [&](const PassDraw &draw) {
            if (!active_draw(draw, visibility)) {
                return false;
            }
            const auto *ranges = draw_ranges(draw, visibility);
            if (!ranges) {
                return true;
            }
            return std::ranges::any_of(*ranges, [&](const auto &range) {
                return std::max(range.begin, draw.first_instance) <
                    std::min(range.end, draw.first_instance + draw.instances);
            });
        });
    }
    void PassRenderer::submitted() {
        impl->slot_initialized = true;
    }

    bool PassRenderer::record(VkCommandBuffer commands,
        PassStatistics &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::uint32_t> order,
        const DrawVisibility *visibility,
        SurfaceMode mode,
        std::uint32_t display_flags,
        std::uint32_t path_samples,
        PassRecordPart part,
        bool denoised) {
        QCODEX_MEASURE_SCOPE(Render::RecordPasses);
        QCODEX_MEASURE_GPU_SCOPE(Render::Passes, *impl->context, commands);
        auto &self = *impl;
        const auto &vk = self.context->api();
        PassStatistics stats;
        self.recording = {};
        if (part != PassRecordPart::display) {
            self.written_outputs.clear();
        }
        if (!order.empty() && order.size() != self.prepared.size()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.pass-renderer.pass_order_size_differs_from_its_plan")};
            return false;
        }
        if (!order.empty() && !std::ranges::equal(self.validated_order, order)) {
            std::vector<std::size_t> positions(self.prepared.size(), self.prepared.size());
            for (std::size_t at = 0; at < order.size(); ++at) {
                if (order[at] >= positions.size() || positions[order[at]] != positions.size()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_render_input", "Graph pass order is not a permutation"};
                    return false;
                }
                const auto group = self.plan->graph.passes[at].sort_group;
                if (order[at] != at && (!group || self.plan->graph.passes[order[at]].sort_group != group)) {
                    operation_failure = {
                        "invalid_render_input", "Graph order moves a fixed pass: " + self.plan->graph.passes[at].name};
                    return false;
                }
                positions[order[at]] = at;
            }
            for (std::size_t index = 0; index < self.prepared.size(); ++index) {
                for (const auto producer : self.prepared[index].producers) {
                    if (positions[producer] >= positions[index]) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            "Graph pass order places a consumer before its producer: " + self.prepared[index].name};
                        return false;
                    }
                }
            }
        }
        self.validated_order.assign(order.begin(), order.end());
        const GraphicsPipeline *bound_pipeline = nullptr;
        const Bindings *bound_descriptors = nullptr;
        VkExtent2D bound_extent{};
        std::vector<VkBuffer> bound_vertices(self.context->info().limits.maxVertexInputBindings, VK_NULL_HANDLE);
        VkBuffer bound_indices = VK_NULL_HANDLE;
        /** @brief 仅在附件继续 LOAD 且无需外部依赖转换时延续动态 rendering；失败也结清作用域。 */
        struct RenderingScope {
            VkCommandBuffer commands;
            const vulkan::Context &context;
            const Impl::Prepared *pass = nullptr;
            const RenderPass *definition = nullptr;
            void end() {
                if (pass) {
                    context.api().vkCmdEndRendering(commands);
                    pass = nullptr;
                    definition = nullptr;
                }
            }
            ~RenderingScope() {
                end();
            }
        } rendering_scope{commands, *self.context};
        const auto can_continue = [&](const Impl::Prepared &next, const RenderPass &selection) {
            if (!rendering_scope.pass || !next.graphics || selection.purpose != rendering_scope.definition->purpose ||
                selection.path_sample != rendering_scope.definition->path_sample) {
                return false;
            }
            const auto &a = *rendering_scope.pass;
            const auto &before = std::get<PassGraphics>(rendering_scope.definition->value);
            const auto &after = std::get<PassGraphics>(selection.value);
            if (before.extent.width != after.extent.width || before.extent.height != after.extent.height ||
                before.state.samples != after.state.samples ||
                before.state.stencil_format != after.state.stencil_format ||
                before.depth.has_value() != after.depth.has_value() || a.colors.size() != next.colors.size()) {
                return false;
            }
            for (std::size_t n = 0; n < a.colors.size(); ++n) {
                const auto &left = a.colors[n];
                const auto &right = next.colors[n];
                if (right.loadOp != VK_ATTACHMENT_LOAD_OP_LOAD || left.storeOp != VK_ATTACHMENT_STORE_OP_STORE ||
                    right.storeOp != left.storeOp || left.imageView != right.imageView ||
                    left.imageLayout != right.imageLayout || left.resolveMode != right.resolveMode ||
                    left.resolveImageView != right.resolveImageView ||
                    left.resolveImageLayout != right.resolveImageLayout) {
                    return false;
                }
            }
            if (after.depth &&
                (next.depth.loadOp != VK_ATTACHMENT_LOAD_OP_LOAD || a.depth.imageView != next.depth.imageView ||
                    a.depth.imageLayout != next.depth.imageLayout || a.depth.storeOp != VK_ATTACHMENT_STORE_OP_STORE)) {
                return false;
            }
            for (const auto &access : *next.access) {
                if (access.attachment) {
                    continue;
                }
                const auto &state = self.inputs[access.input_index]->state;
                if (((state.access | access.access) & writes) ||
                    (self.inputs[access.input_index]->image && state.layout != access.layout)) {
                    return false;
                }
            }
            return true;
        };
        self.advance_uploads();
        if (self.upload_cursor != self.pending_uploads.size()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.pass-renderer.pass_resource_uploads_are_not_ready",
                    {self.pending_uploads[self.upload_cursor].first})};
            return false;
        }
        if (part == PassRecordPart::display && !self.sampling_ready) {
            operation_failure = {"invalid_render_input", "Display requires the matching sampling segment"};
            return false;
        }
        self.sampling_ready = false;
        if (part != PassRecordPart::display) {
            self.active_inputs = self.initial_inputs;
            for (const auto &[index, resource] : self.host_inputs) {
                self.active_inputs[index] = resource->host_value_valid;
            }
            for (auto *resource : self.history_buffers) {
                if (resource->state.access) {
                    continue;
                }
                if (!self.buffer_access(commands,
                        *resource,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        operation_failure)) {
                    return false;
                }
                vk.vkCmdFillBuffer(commands, resource->buffer->handle(), 0, VK_WHOLE_SIZE, 0);
            }
            for (auto *resource : self.history_images) {
                if (resource->state.layout != VK_IMAGE_LAYOUT_UNDEFINED) {
                    continue;
                }
                if (!self.image_access(commands,
                        *resource,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        operation_failure)) {
                    return false;
                }
                const auto &description = resource->image->description();
                const VkImageSubresourceRange range{
                    description.aspect, 0, description.mip_levels, 0, description.array_layers};
                const VkClearColorValue clear{};
                vk.vkCmdClearColorImage(
                    commands, resource->image->handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
            }
        }
        bool display_part = false;
        for (std::size_t sequence = 0; sequence < self.prepared.size(); ++sequence) {
            const auto index = order.empty() ? sequence : order[sequence];
            const auto &pass = self.prepared.at(index);
            if (!(self.plan->graph.passes[index].surface_modes & (1u << static_cast<std::uint32_t>(mode)))) {
                continue;
            }
            const auto &selection = self.plan->graph.passes[index];
            if (selection.purpose == PassPurpose::slot_setup && self.slot_initialized) {
                continue;
            }
            if (selection.purpose == PassPurpose::denoise_unpack ||
                selection.purpose == PassPurpose::display_composite) {
                display_part = true;
            }
            if ((part == PassRecordPart::sampling && display_part) ||
                (part == PassRecordPart::display && !display_part) ||
                (!denoised &&
                    (selection.purpose == PassPurpose::denoise_pack ||
                        selection.purpose == PassPurpose::denoise_unpack))) {
                continue;
            }

            if (selection.path_sample && *selection.path_sample >= path_samples) {
                continue;
            }
            if ((selection.display_mask && !(selection.display_mask & display_flags)) ||
                (selection.hide_when_facing && (display_flags & display_facing))) {
                continue;
            }
            if (visibility && !pass_has_visible_work(selection, *visibility)) {
                continue;
            }
            for (const auto &access : *pass.access) {
                auto &valid = self.active_inputs[access.input_index];
                if ((access.access & ~writes) && !valid) {
                    operation_failure = {"invalid_render_input",
                        "Inactive or discarded graph input: " + *access.id + " in " + selection.name};
                    return false;
                }
                if (access.access & writes) {
                    valid = !access.discard;
                }
            }
            if (!pass.graphics) {
                rendering_scope.end();
            }
            if (const auto *build = std::get_if<PassAccelerationBuild>(&self.plan->graph.passes[index].value)) {
                auto *target = pass.destination;
                for (const auto &access : *pass.access) {
                    auto *source = self.inputs[access.input_index];
                    if (source->buffer) {
                        if (!self.buffer_access(commands, *source, access.stages, access.access, operation_failure)) {
                            return false;
                        }
                    }
                }
                if (!build->once || !target->acceleration_built || target->acceleration_dirty) {
                    if (!target->acceleration->record_build(commands,
                            target->ray_geometry,
                            target->ray_ranges,
                            operation_failure,
                            build->update && target->acceleration_built)) {
                        return false;
                    }

                    target->acceleration_built = true;
                    target->acceleration_dirty = false;
                }
                continue;
            }
            if (const auto *fill = std::get_if<PassBufferFill>(&self.plan->graph.passes[index].value)) {
                if (!self.buffer_access(commands,
                        *pass.destination,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        operation_failure)) {
                    return false;
                }

                vk.vkCmdFillBuffer(commands, pass.destination->buffer->handle(), 0, VK_WHOLE_SIZE, fill->value);
                if (self.watched_outputs.contains(fill->destination)) {
                    self.written_outputs.insert(fill->destination);
                }
                continue;
            }
            if (const auto *clear = std::get_if<PassImageClear>(&self.plan->graph.passes[index].value)) {
                if (!self.image_access(commands,
                        *pass.destination,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        operation_failure)) {
                    return false;
                }

                const auto &image = *pass.destination->image;
                const auto &d = image.description();
                const VkImageSubresourceRange range{d.aspect, 0, d.mip_levels, 0, d.array_layers};
                if (d.aspect & VK_IMAGE_ASPECT_DEPTH_BIT) {
                    const VkClearDepthStencilValue value{clear->value[0], 0};
                    vk.vkCmdClearDepthStencilImage(
                        commands, image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
                } else {
                    VkClearColorValue color{};
                    std::copy(clear->value.begin(), clear->value.end(), color.float32);
                    vk.vkCmdClearColorImage(
                        commands, image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
                }
                if (self.watched_outputs.contains(clear->destination)) {
                    self.written_outputs.insert(clear->destination);
                }
                continue;
            }
            if (const auto *copy = std::get_if<PassImageCopy>(&self.plan->graph.passes[index].value)) {
                if (!self.image_access(commands,
                        *pass.source,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_READ_BIT,
                        operation_failure)) {
                    return false;
                }

                if (!self.image_access(commands,
                        *pass.destination,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        operation_failure)) {
                    return false;
                }

                const auto &a = *pass.source->image;
                const auto &d = a.description();
                VkImageCopy region{};
                region.srcSubresource = {d.aspect, 0, 0, d.array_layers};
                region.dstSubresource = {d.aspect, copy->destination_mip, 0, d.array_layers};
                region.extent = {d.size.width, d.size.height, d.depth};
                vk.vkCmdCopyImage(commands,
                    a.handle(),
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    pass.destination->image->handle(),
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    1,
                    &region);
                if (self.watched_outputs.contains(copy->destination)) {
                    self.written_outputs.insert(copy->destination);
                }
                continue;
            }
            if (!self.watched_outputs.empty()) {
                for (const auto &access : *pass.access) {
                    if ((access.access & writes) && self.watched_outputs.contains(*access.id)) {
                        self.written_outputs.insert(*access.id);
                    }
                }
                if (const auto *graphics = std::get_if<PassGraphics>(&self.plan->graph.passes[index].value)) {
                    for (const auto &color : graphics->colors) {
                        if (self.watched_outputs.contains(color.image)) {
                            self.written_outputs.insert(color.image);
                        }
                    }
                }
            }
            const bool continuing = can_continue(pass, selection);
            if (!continuing) {
                rendering_scope.end();
            }
            for (const auto &access : *pass.access) {
                if (continuing && access.attachment) {
                    continue;
                }
                if (self.inputs[access.input_index]->image) {
                    if (!self.image_access(commands,
                            *self.inputs[access.input_index],
                            access.layout,
                            access.stages,
                            access.access,
                            operation_failure)) {
                        return false;
                    }

                } else if (self.inputs[access.input_index]->buffer) {
                    if (!self.buffer_access(commands,
                            *self.inputs[access.input_index],
                            access.stages,
                            access.access,
                            operation_failure)) {
                        return false;
                    }
                }
            }
            if (pass.compute) {
                const auto &definition = std::get<PassCompute>(self.plan->graph.passes[index].value);
                if (definition.indirect) {
                    if (!pass.compute->record_indirect(commands,
                            *pass.bindings,
                            *pass.indirect->buffer,
                            definition.indirect->second,
                            operation_failure)) {
                        return false;
                    }
                } else {
                    if (!pass.compute->record(commands, *pass.bindings, definition.groups, operation_failure)) {
                        return false;
                    }
                }

                ++stats.compute_dispatches;
                continue;
            }
            const auto &definition = std::get<PassGraphics>(self.plan->graph.passes[index].value);
            const auto &colors = pass.colors;
            const auto &depth = pass.depth;
            VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
            rendering.renderArea.extent = definition.extent;
            rendering.layerCount = 1;
            rendering.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
            rendering.pColorAttachments = colors.data();
            rendering.pDepthAttachment = definition.depth ? &depth : nullptr;
            if (definition.depth && definition.state.stencil_format != VK_FORMAT_UNDEFINED) {
                rendering.pStencilAttachment = &depth;
            }
            if (!continuing) {
                ++self.recording.scopes;
                vk.vkCmdBeginRendering(commands, &rendering);
            }
            rendering_scope.pass = &pass;
            rendering_scope.definition = &selection;
            std::uint32_t bound_sets = 0;
            if (!pass.bindings->bind(
                    commands, VK_PIPELINE_BIND_POINT_GRAPHICS, operation_failure, bound_descriptors, &bound_sets)) {
                return false;
            }
            self.recording.descriptor_binds += bound_sets != 0;
            self.recording.descriptor_sets += bound_sets;
            bound_descriptors = pass.bindings.get();
            if (bound_pipeline != pass.graphics.get() || bound_extent.width != definition.extent.width ||
                bound_extent.height != definition.extent.height) {
                pass.graphics->bind_state(commands, definition.extent);
                bound_pipeline = pass.graphics.get();
                bound_extent = definition.extent;
                ++self.recording.graphics_binds;
            }

            for (std::size_t draw_index = 0; draw_index < definition.draws.size(); ++draw_index) {
                const auto &draw = definition.draws[draw_index];
                const auto &buffers = pass.draws[draw_index];
                if (visibility && !active_draw(draw, *visibility)) {
                    continue;
                }
                if (buffers.instances &&
                    (!buffers.instances->host_value_valid ||
                        buffers.instances->host_value.size() % draw.uploaded_instances->second)) {
                    operation_failure = {"invalid_render_input", "Missing or incomplete instance upload"};
                    return false;
                }
                if (definition.state.stencil) {
                    vk.vkCmdSetStencilReference(commands, VK_STENCIL_FACE_FRONT_AND_BACK, draw.stencil_reference);
                }
                for (const auto &[binding, buffer] : buffers.vertices) {
                    if (bound_vertices.at(binding) == buffer) {
                        continue;
                    }
                    bound_vertices[binding] = buffer;
                    const VkDeviceSize offset = 0;
                    ++self.recording.vertex_binds;
                    vk.vkCmdBindVertexBuffers(commands, binding, 1, &buffer, &offset);
                }
                if (buffers.indices && bound_indices != buffers.indices) {
                    bound_indices = buffers.indices;
                    ++self.recording.index_binds;
                    vk.vkCmdBindIndexBuffer(commands, buffers.indices, 0, VK_INDEX_TYPE_UINT32);
                }
                bool emitted = false;
                const auto emit = [&](std::uint32_t first, std::uint32_t end) {
                    if (first >= end) {
                        return;
                    }
                    if (!emitted) {
                        ++self.recording.draw_items;
                        emitted = true;
                        if (draw.observation_id) {
                            stats.source_draws.push_back({draw.observation_id});
                        }
                    }
                    if (draw.observation_id) {
                        auto &record = stats.source_draws.back();
                        ++record.draw_calls;
                        record.instances += end - first;
                    }
                    self.recording.instances += end - first;
                    if (selection.purpose == PassPurpose::display_composite) {
                        stats.recorded_display = selection.name;
                    }
                    ++stats.draw_calls;
                    if (definition.state.topology == VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST) {
                        stats.triangles += std::uint64_t(draw.count / 3) * (end - first);
                    }
                    if (draw.index_buffer.empty()) {
                        vk.vkCmdDraw(commands, draw.count, end - first, draw.first_vertex, first);
                    } else {
                        vk.vkCmdDrawIndexed(
                            commands, draw.count, end - first, draw.first_index, draw.vertex_offset, first);
                    }
                };
                if (const auto *ranges = visibility ? draw_ranges(draw, *visibility) : nullptr) {
                    for (const auto &range : *ranges) {
                        emit(std::max(range.begin, draw.first_instance),
                            std::min(range.end, draw.first_instance + draw.instances));
                    }
                } else {
                    const auto count = buffers.instances
                        ? static_cast<unsigned>(buffers.instances->host_value.size() / draw.uploaded_instances->second)
                        : draw.instances;
                    if (count) {
                        emit(draw.first_instance, draw.first_instance + count);
                    }
                }
            }
        }
        rendering_scope.end();
        QCODEX_MEASURE_COUNT(Render::ImageBarriers, self.recording.image_barriers);
        QCODEX_MEASURE_COUNT(Render::BufferBarriers, self.recording.buffer_barriers);
        QCODEX_MEASURE_COUNT(Render::RenderingScopes, self.recording.scopes);
        QCODEX_MEASURE_COUNT(Render::GraphicsBinds, self.recording.graphics_binds);
        QCODEX_MEASURE_COUNT(Render::VertexBinds, self.recording.vertex_binds);
        QCODEX_MEASURE_COUNT(Render::IndexBinds, self.recording.index_binds);
        self.sampling_ready = part == PassRecordPart::sampling;
        QCODEX_MEASURE_COUNT(Render::DrawItems, self.recording.draw_items);
        QCODEX_MEASURE_COUNT(Render::DescriptorBinds, self.recording.descriptor_binds);
        QCODEX_MEASURE_COUNT(Render::DescriptorSets, self.recording.descriptor_sets);
        QCODEX_MEASURE_COUNT(Render::DrawInstances, self.recording.instances);
        QCODEX_MEASURE_COUNT(Render::DrawCalls, stats.draw_calls);
        QCODEX_MEASURE_COUNT(Render::DrawTriangles, stats.triangles);
        operation_output = std::move(stats);
        return true;
    }
} // namespace qcodex::render
