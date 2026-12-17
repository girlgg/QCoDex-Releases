#include <qcodex/measurement/scope.hpp>
#include <qcodex/vulkan/measurement.hpp>
#include <qcodex/render/renderer.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include "denoiser.hpp"
#include <qcodex/render/device_cache.hpp>
#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <chrono>
#include <unordered_set>

namespace qcodex::render {
    namespace {
        /** @brief 按原根视区逆序进行严格包含测试，使用来源相机坐标。 */
        std::optional<std::uint32_t> sky_fallback_view_region(
            const MapSkyIrradiance::ViewFallback &fallback, const Point3 &eye) {
            // MP 086ae4cd–086ae549 / SP 0852cf5d–0852cfd9。重叠时先取较高的运行时索引。
            for (std::size_t index = fallback.regions.size(); index > 0; --index) {
                const auto &region = fallback.regions[index - 1];
                if (region && std::abs(eye[0] - region->center[0]) < region->half_extent[0] &&
                    std::abs(eye[1] - region->center[1]) < region->half_extent[1] &&
                    std::abs(eye[2] - region->center[2]) < region->half_extent[2]) {
                    return static_cast<std::uint32_t>(index - 1);
                }
            }
            // MP 086ae55b、086ae679、086ae717 / SP 0852cfeb、0852d109、0852d1a7。
            // 根 World 原标志开启时取第 0 行。普通单根只有一行时，两种原选区规则都取该行。
            if (!fallback.regions.empty() && (fallback.first_on_miss || fallback.regions.size() == 1)) {
                return 0;
            }
            return std::nullopt;
        }

        /** @brief 从当前原回退球谐重建两组地图边界系数。 */
        MapSkyIrradiance::BoundaryCoefficients reproject_sky_boundary(
            const std::array<Point3, 3> &weights, const MapSkyIrradiance::FallbackCoefficients &coefficients) {
            // MP 086e2e59–086e3085 / SP 0855c6ad–0855c8d2：一阶球谐按 2/3 展开。
            const auto project = [&](std::size_t group, std::size_t lane) {
                const float scale = lane == 0 ? 1.f : 2.f / 3.f;
                const auto &weight = weights[group];
                const float red = MapSkyIrradiance::decode_probe_half(coefficients[0][lane]) * scale;
                const float green = MapSkyIrradiance::decode_probe_half(coefficients[1][lane]) * scale;
                const float blue = MapSkyIrradiance::decode_probe_half(coefficients[2][lane]) * scale;
                return (red * weight[0] + green * weight[1]) + blue * weight[2];
            };
            // MP 086e32de–086e34a7 / SP 0855cb26–0855ccef：后两组只取原球谐的 0、2 项。
            return {{{project(0, 0), project(0, 1), project(0, 2), project(0, 3)},
                {project(1, 0), project(1, 2), project(2, 0), project(2, 2)}}};
        }

        /** @brief 普通原优先级和近视平面顺序，按前向视锥选取最多 96 个候选。 */
        auto reflection_frame(
            std::span<const MapReflectionProbe> probes, const VisibilityView &view, bool has_receiver_irradiance) {
            std::array<MapReflectionProbe, max_map_reflection_probes> selected{};
            const auto &clip = view.source_clip;
            std::array<std::array<float, 4>, 6> planes{};
            for (std::size_t i = 0; i < 4; ++i) {
                planes[0][i] = clip[i * 4 + 3] + clip[i * 4];
                planes[1][i] = clip[i * 4 + 3] - clip[i * 4];
                planes[2][i] = clip[i * 4 + 3] + clip[i * 4 + 1];
                planes[3][i] = clip[i * 4 + 3] - clip[i * 4 + 1];
                planes[4][i] = clip[i * 4 + 2];
                planes[5][i] = clip[i * 4 + 3] - clip[i * 4 + 2];
            }
            const auto dot = [](const auto &a, const auto &b) {
                return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
            };
            const auto radius = [&](const MapReflectionProbe &probe, const auto &direction) {
                return std::abs(dot(probe.axes[0], direction) * probe.axes[0][3]) +
                    std::abs(dot(probe.axes[1], direction) * probe.axes[1][3]) +
                    std::abs(dot(probe.axes[2], direction) * probe.axes[2][3]);
            };
            struct VisibleProbe {
                const MapReflectionProbe *probe;
                float depth;
            };
            std::vector<VisibleProbe> visible;
            visible.reserve(probes.size());
            const std::array<float, 3> forward{clip[3], clip[7], clip[11]};
            for (const auto &probe : probes) {
                if (!has_receiver_irradiance && probe.inverse_fade_negative[3] != 0.f) {
                    continue;
                }
                if (std::ranges::any_of(planes, [&](const auto &plane) {
                    return dot(probe.center_radiance, plane) + plane[3] + radius(probe, plane) < 0.f;
                })) {
                    continue;
                }
                visible.push_back({&probe, dot(probe.center_radiance, forward) - radius(probe, forward)});
            }
            std::stable_sort(visible.begin(), visible.end(), [](const VisibleProbe &a, const VisibleProbe &b) {
                const auto a_priority = a.probe->indices[1], b_priority = b.probe->indices[1];
                return a_priority != b_priority ? a_priority > b_priority : a.depth < b.depth;
            });
            const auto count = std::min(visible.size(), selected.size());
            for (std::size_t i = 0; i < count; ++i) {
                selected[i] = *visible[i].probe;
            }
            selected.front().indices[3] = static_cast<std::uint32_t>(count);
            return selected;
        }

        /** @brief 保留固定单帧的实际 pass 边和外部读写，不改原始场景的来源或实例范围。 */
        bool restrict_fixed_frame(RenderViewPlan &plan,
            const DrawVisibility &visibility,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            QCODEX_MEASURE_SCOPE(Render::RestrictFixedFrame);
            std::unordered_set<std::string_view> resource_ids;
            resource_ids.reserve(plan.passes.resources.size());
            for (const auto &resource : plan.passes.resources) {
                if (resource.id.empty() || !resource_ids.insert(resource.id).second) {
                    failure = {"invalid_render_input", "Duplicate or empty pass resource identity"};
                    return false;
                }
            }
            std::unordered_set<std::string> used{plan.output,
                plan.frame_uniform,
                plan.lights_buffer,
                plan.map_reflection_buffer,
                plan.map_regional_rain_buffer,
                plan.map_sky_irradiance_parameters,
                plan.exposure_buffer,
                plan.joints_buffer,
                plan.skeleton_joints_buffer,
                plan.skeleton_bones_buffer,
                plan.camera_composition_frame_uniform};
            auto &passes = plan.passes.passes;
            constexpr auto excluded = UINT32_MAX;
            std::vector<std::uint32_t> remap(passes.size(), excluded);
            std::size_t kept = 0;
            for (std::size_t index = 0; index < passes.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto &pass = passes[index];
                if (!(pass.surface_modes & (1u << static_cast<std::uint32_t>(SurfaceMode::lit))) || pass.display_mask ||
                    !pass_has_visible_work(pass, visibility)) {
                    continue;
                }
                std::visit([&](const auto &operation) {
                    using T = std::decay_t<decltype(operation)>;
                    if constexpr (requires { operation.bindings; }) {
                        for (const auto &binding : operation.bindings) {
                            used.insert(binding.resource);
                        }
                    }
                    if constexpr (std::is_same_v<T, PassGraphics>) {
                        for (const auto &color : operation.colors) {
                            used.insert(color.image);
                            used.insert(color.resolve_image);
                        }
                        if (operation.depth) {
                            used.insert(operation.depth->image);
                        }
                        for (const auto &draw : operation.draws) {
                            used.insert(draw.index_buffer);
                            for (const auto &binding : draw.vertex_buffers) {
                                used.insert(binding.second);
                            }
                        }
                    } else if constexpr (std::is_same_v<T, PassCompute>) {
                        if (operation.indirect) {
                            used.insert(operation.indirect->first);
                        }
                    } else {
                        used.insert(operation.destination);
                        if constexpr (std::is_same_v<T, PassImageCopy>) {
                            used.insert(operation.source);
                        }
                    }
                }, pass.value);
                remap[index] = static_cast<std::uint32_t>(kept);
                if (index != kept) {
                    passes[kept] = std::move(pass);
                }
                ++kept;
            }
            passes.erase(passes.begin() + kept, passes.end());
            for (auto &entries : plan.sort_ranges) {
                std::erase_if(entries, [&](const auto &entry) {
                    return remap[entry.pass] == excluded;
                });
                for (auto &entry : entries) {
                    entry.pass = remap[entry.pass];
                }
            }
            std::erase_if(plan.draw_uniforms, [&](const auto &draw) {
                return !used.contains(draw.uniform);
            });
            resource_ids.clear();
            std::erase_if(plan.passes.resources, [&](const auto &resource) {
                return !used.contains(resource.id);
            });
            QCODEX_MEASURE_COUNT(Render::FixedFrameResources, plan.passes.resources.size());
            return true;
        }
    } // namespace
    struct Renderer::DenoiseExecution {
        struct Slot {
            std::unique_ptr<Denoiser> processor;
            std::unique_ptr<vulkan::TimestampIntervals> timestamps;
            std::unique_ptr<vulkan::CommandBatch> sampling, synchronization;
            bool timed_filter = false;
            bool applicable = true;
            DenoiseOptions options;
            DenoiseReport report;
            std::uint64_t result_generation = 0;
            std::chrono::steady_clock::time_point last_update;
        };
        std::shared_ptr<DeviceCache> device;
        bool supported(DenoiserKind kind, diagnostics::Failure &failure) {
            const auto capabilities = device->denoisers();
            const auto &capability = capabilities[kind == DenoiserKind::optix ? 1 : 0];
            if (!capability.available) {
                failure = {"denoiser_unavailable", capability.reason};
            }
            return capability.available;
        }
        DenoiseOptions preferences;
        std::string buffer;
        std::vector<Slot> slots;
        std::uint64_t generation = 1;
    };
    DenoiseReport Renderer::denoise_report(std::uint32_t slot) const {
        if (!denoise_execution) {
            return {};
        }
        const auto &state = denoise_execution->slots.at(slot);
        if (!state.applicable) {
            DenoiseReport report;
            report.requested = state.options.kind;
            return report;
        }
        return state.report;
    }
    bool Renderer::finish_denoising(std::uint32_t slot, DenoiseReport &report, diagnostics::Failure &failure) {
        if (!denoise_execution) {
            report = {};
            return true;
        }
        auto &state = denoise_execution->slots.at(slot);
        if (state.report.state == DenoiseState::queued) {
            if (!state.synchronization || !state.synchronization->wait_for(0)) {
                failure = {"denoise_incomplete", "Denoising has not reached its actual Vulkan completion fence"};
                return false;
            }
            if (!state.processor->complete(state.report.filter_ns, failure)) {
                state.report.state = DenoiseState::failed;
                state.report.failure = failure;
            } else {
                state.report.state = DenoiseState::complete;
            }
        }
        if (state.timestamps) {
            const auto intervals = state.timestamps->nanoseconds(0, 3);
            if (intervals.size() == 3) {
                state.report.sampling_ns = intervals[0];
                state.report.interop_ns = state.timed_filter ? std::optional(intervals[1]) : std::nullopt;
                state.report.display_ns = intervals[2];
            }
        }
        report = denoise_report(slot);
        if (report.failure) {
            failure = *report.failure;
            return false;
        }
        return true;
    }
    bool Renderer::open(OpenRequest request,
        jobs::Executor &jobs,
        std::shared_ptr<Renderer> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        auto context = std::move(request.context);
        auto scene = std::move(request.scene);
        auto plan = std::move(request.plan);
        const auto frame_slots = request.frame_slots;
        auto staging = std::move(request.staging);
        auto previous = std::move(request.previous);
        auto shared_scene = std::move(request.shared_scene);
        if (previous && previous->context != context) {
            previous.reset();
        }
        QCODEX_MEASURE_SCOPE(Render::PrepareScene);
        if (!context || !scene || !frame_slots) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "A renderer requires a device, scene and frame slots"};
            return false;
        }
        if ((plan.technique == Technique::path_tracing) && !context->info().rays.ray_query) {
            operation_failure = diagnostics::Failure{
                "ray_tracing_unavailable", "The selected Vulkan device does not support enabled Ray Query"};
            return false;
        }
        if (plan.technique == Technique::deferred && context->info().limits.maxColorAttachments < 6) {
            operation_failure = diagnostics::Failure{
                "deferred_attachments_unavailable", "Deferred rendering requires six color attachments on this device"};
            return false;
        }
        if (shared_scene &&
            (shared_scene->scene != scene || !shared_scene->ready() || shared_scene->context != context)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Shared render geometry requires the same uploaded scene and device"};
            return false;
        }
        for (auto &resource : plan.passes.resources) {
            const auto *buffer = std::get_if<PassBuffer>(&resource.value());
            if (!buffer) {
                continue;
            }
            if (resource.id == plan.denoise_buffer && buffer->size > context->info().limits.maxStorageBufferRange) {
                operation_failure = {"resource_limit",
                    "Path guide buffer requires " + std::to_string(buffer->size) + " bytes; maxStorageBufferRange=" +
                        std::to_string(context->info().limits.maxStorageBufferRange)};
                return false;
            }
            if (buffer->external_shared && !context->info().external_interop) {
                auto fallback = *buffer;
                fallback.external_shared = false;
                resource = PassResource{resource.id, std::move(fallback), resource.immutable, resource.lifetime};
            }
        }
        auto result = std::make_shared<Renderer>();
        result->context = context;
        result->scene = std::move(scene);
        if (plan.technique == Technique::path_tracing && !plan.denoise_buffer.empty()) {
            result->denoise_execution = std::make_shared<DenoiseExecution>();
            result->denoise_execution->device =
                plan.passes.device_programs ? plan.passes.device_programs : std::make_shared<DeviceCache>(context);
            result->denoise_execution->preferences = plan.denoise;
            result->denoise_execution->buffer = plan.denoise_buffer;
            result->denoise_execution->slots.resize(frame_slots);
        }
        auto &view = result->view;
        for (const auto &mesh : result->scene->meshes) {
            result->placements.push_back(mesh.placement);
        }
        if (plan.fixed_visibility) {
            if (plan.technique != Technique::forward || previous || shared_scene) {
                operation_failure = {"invalid_render_input", "Fixed visibility requires a fresh forward capture"};
                return false;
            }
            const DrawVisibility *visible;
            if (!view.visibility.update(result->placements, *plan.fixed_visibility, visible, operation_failure) ||
                !restrict_fixed_frame(plan, *visible, operation_failure, cancel)) {
                return false;
            }
            view.fixed_visibility = plan.fixed_visibility;
        }
        view.path_batch_samples = plan.path_batch_samples;
        view.recorded_samples.resize(frame_slots);
        view.frame = plan.frame;
        result->prepared_surface_weather =
            {plan.frame.map_weather[0], plan.frame.map_weather[1], plan.frame.map_time[1]};
        view.extent = plan.extent;
        view.technique = plan.technique;
        view.has_environment = plan.has_environment;
        view.has_water_sun_history = plan.has_water_sun_history;
        view.output = std::move(plan.output);
        view.frame_uniform = std::move(plan.frame_uniform);
        view.camera_composition_frame_uniform = std::move(plan.camera_composition_frame_uniform);
        view.lights_buffer = std::move(plan.lights_buffer);
        view.map_reflection_lighting = std::move(plan.map_reflection_lighting);
        view.map_reflection_buffer = std::move(plan.map_reflection_buffer);
        view.map_regional_rain_buffer = std::move(plan.map_regional_rain_buffer);
        view.map_regional_rain_upload.resize(plan.map_regional_rain_capacity * sizeof(MapRegionalRainVolume));
        view.map_sky_irradiance = std::move(plan.map_sky_irradiance);
        view.map_sky_irradiance_parameters = std::move(plan.map_sky_irradiance_parameters);
        view.exposure_buffer = std::move(plan.exposure_buffer);
        view.joints_buffer = std::move(plan.joints_buffer);
        view.skin_frame_control = std::move(plan.skin_frame_control);
        view.skeleton_joints_buffer = std::move(plan.skeleton_joints_buffer);
        view.skeleton_bones_buffer = std::move(plan.skeleton_bones_buffer);
        view.draw_uniforms = std::move(plan.draw_uniforms);
        view.draw_highlights.resize(frame_slots);
        view.sort_ranges = std::move(plan.sort_ranges);
        view.recorded_frames.resize(frame_slots);
        view.recorded_commands.resize(frame_slots, VK_NULL_HANDLE);
        view.order.resize(plan.passes.passes.size());
        std::iota(view.order.begin(), view.order.end(), 0u);
        const auto started = std::chrono::steady_clock::now();
        for (const auto &pass : plan.passes.passes) {
            if (const auto *graphics = std::get_if<PassGraphics>(&pass.value)) {
                if (qcodex::shader::SharedArtifact validated_value; !prepare_pass_shader(plan.passes,
                        graphics->source,
                        graphics->vertex,
                        shader::Stage::vertex,
                        validated_value,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                if (qcodex::shader::SharedArtifact validated_value; !graphics->fragment.empty() &&
                    !prepare_pass_shader(plan.passes,
                        graphics->source,
                        graphics->fragment,
                        shader::Stage::fragment,
                        validated_value,
                        operation_failure,
                        cancel)) {
                    return false;
                }
            } else if (const auto *compute = std::get_if<PassCompute>(&pass.value)) {
                qcodex::shader::SharedArtifact validation;
                if (!prepare_pass_shader(plan.passes,
                        compute->source,
                        compute->entry,
                        shader::Stage::compute,
                        validation,
                        operation_failure,
                        cancel)) {
                    return false;
                }
            }
        }
        result->statistics.shaders_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        for (std::uint32_t slot = 0; slot < frame_slots; ++slot) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::unique_ptr<qcodex::render::PassRenderer> execution;
            if (!PassRenderer::open(context,
                    plan.passes,
                    jobs,
                    staging,
                    execution,
                    operation_failure,
                    cancel,
                    previous && slot < previous->view.frame_executions.size()
                        ? previous->view.frame_executions[slot].get()
                        : nullptr,
                    view.frame_executions.empty()
                        ? (shared_scene ? shared_scene->view.frame_executions.front().get() : nullptr)
                        : view.frame_executions.front().get(),
                    view.frame_executions.empty() ? nullptr : view.frame_executions.front().get())) {
                return false;
            }
            const auto stats = execution->preparation_statistics();
            result->statistics.resources_ms += double(stats.resources_ns) / 1e6;
            result->statistics.passes_ms += double(stats.passes_ns) / 1e6;
            if (result->denoise_execution) {
                auto &state = result->denoise_execution->slots[slot];
                state.options = plan.denoise;
                state.report.requested = plan.denoise.kind;
                if (plan.denoise.enabled) {
                    const vulkan::Buffer *buffer = nullptr;
                    diagnostics::Failure denoise_failure;
                    if (!execution->buffer(plan.denoise_buffer, buffer, operation_failure)) {
                        return false;
                    }
                    if (result->denoise_execution->supported(plan.denoise.kind, denoise_failure) &&
                        Denoiser::open(
                            context, plan.denoise.kind, *buffer, plan.extent, state.processor, denoise_failure)) {
                        state.report.actual = plan.denoise.kind;
                        state.report.state = DenoiseState::ready;
                    } else {
                        state.report.state = DenoiseState::unavailable;
                        state.report.failure = std::move(denoise_failure);
                    }
                }
            }
            view.frame_executions.push_back(std::move(execution));
        }
        operation_output = std::move(result);
        return true;
    }
    bool Renderer::begin_frame_capture(std::uint32_t slot,
        std::int64_t frame_number,
        double time_seconds,
        std::uint64_t maximum_bytes,
        std::unique_ptr<FrameReadback> &operation_output,
        diagnostics::Failure &operation_failure) {
        return FrameReadback::open(
            shared_from_this(), slot, frame_number, time_seconds, maximum_bytes, operation_output, operation_failure);
    }
    bool Renderer::record_uploads(VkCommandBuffer commands,
        std::uint32_t slot,
        diagnostics::Failure &operation_failure,
        std::chrono::nanoseconds recording_budget) {
        bool ready;
        if (!view.frame_executions.front()->record_uploads(
                commands, slot, ready, operation_failure, recording_budget)) {
            return false;
        }
        if (ready && !view.ready) {
            if (!view.frame_executions.front()->finish_immutable_uploads(commands, operation_failure)) {
                return false;
            }
        }
        view.ready = ready;
        return true;
    }
    std::uint32_t Renderer::path_samples() const {
        return view.recorded_samples.empty()
            ? 0
            : *std::min_element(view.recorded_samples.begin(), view.recorded_samples.end());
    }

    bool Renderer::wait_upload_preparation(diagnostics::Failure &operation_failure) {
        return view.frame_executions.front()->wait_upload_preparation(operation_failure);
    }
    bool Renderer::fits(VkExtent2D extent, std::uint32_t frame_count) const {
        return extent.width == view.extent.width && extent.height == view.extent.height &&
            frame_count == view.frame_executions.size();
    }
    bool Renderer::output(
        std::uint32_t slot, const vulkan::Image *&operation_output, diagnostics::Failure &operation_failure) const {
        if (slot >= view.frame_executions.size()) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "Frame slot is outside the render view"};
            return false;
        }
        const vulkan::Image *validation_value;
        if (!view.frame_executions[slot]->image(view.output, validation_value, operation_failure)) {
            return false;
        }
        operation_output = validation_value;
        return true;
    }
    bool Renderer::begin_output_capture(std::uint32_t slot,
        std::span<const OutputResource> resources,
        std::uint64_t max_bytes,
        std::unique_ptr<OutputReadback> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!view.ready || slot >= view.frame_executions.size()) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Output capture requires a ready render slot"};
            return false;
        }
        return OutputReadback::open(context,
            *view.frame_executions[slot],
            std::vector<OutputResource>(resources.begin(), resources.end()),
            max_bytes,
            operation_output,
            operation_failure);
    }
    bool Renderer::record(VkCommandBuffer commands,
        std::uint32_t slot,
        const FrameSnapshot &snapshot,
        PassStatistics &operation_output,
        diagnostics::Failure &operation_failure) {
        const auto &view_projection = snapshot.view_projection;
        const auto &inverse = snapshot.inverse;
        const auto &eye = snapshot.eye;
        const auto manual_lod = snapshot.manual_lod;
        auto states = snapshot.states;
        const auto mode = snapshot.mode;
        const auto &lighting = snapshot.lighting;
        const auto display_flags = snapshot.collision_only
            ? display_collision
            : snapshot.display_flags | (snapshot.selected_bone ? display_skeleton : 0u);
        const auto *pose = snapshot.pose;
        const auto *rotation = snapshot.rotation;
        if (snapshot.collision_only) {
            view.pose_states.clear();
            for (const auto &mesh : scene->meshes) {
                const auto key = mesh.placement.state_key;
                if (key >= view.pose_states.size()) {
                    view.pose_states.resize(std::size_t(key) + 1, {false, false});
                }
            }
            states = view.pose_states;
        } else if (pose && !pose->hidden_bones.empty()) {
            view.pose_states.assign(states.begin(), states.end());
            for (const auto &mesh : scene->meshes) {
                if (!mesh.visibility_bone || !std::ranges::binary_search(pose->hidden_bones, *mesh.visibility_bone)) {
                    continue;
                }
                const auto key = mesh.placement.state_key;
                if (key >= view.pose_states.size()) {
                    view.pose_states.resize(std::size_t(key) + 1);
                }
                view.pose_states[key] = {false, false};
            }
            states = view.pose_states;
        }
        QCODEX_MEASURE_SCOPE(Render::RecordFrame);
        context->collect_measurement();
        if (slot >= view.frame_executions.size()) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "Frame slot is outside the render view"};
            return false;
        }
        DenoiseExecution::Slot *denoise = nullptr;
        VkCommandBuffer sampling_commands = commands;
        if (denoise_execution) {
            auto &state = denoise_execution->slots.at(slot);
            DenoiseReport completed;
            diagnostics::Failure completion_failure;
            if (state.report.state == DenoiseState::queued && !finish_denoising(slot, completed, completion_failure) &&
                state.report.state == DenoiseState::queued) {
                operation_failure = std::move(completion_failure);
                return false;
            }
            state.applicable =
                mode == SurfaceMode::lit && lighting.material_view == 0 && !(display_flags & display_facing);
            const auto options = snapshot.denoise.value_or(denoise_execution->preferences);
            if (options != state.options) {
                state.options = options;
                state.report = {};
                state.report.requested = options.kind;
                if (options.enabled) {
                    const vulkan::Buffer *buffer = nullptr;
                    if (!view.frame_executions[slot]->buffer(denoise_execution->buffer, buffer, operation_failure)) {
                        return false;
                    }
                    diagnostics::Failure failure;
                    const bool selected = denoise_execution->supported(options.kind, failure) &&
                        (state.processor ? state.processor->select(options.kind, failure)
                                         : Denoiser::open(
                                               context, options.kind, *buffer, view.extent, state.processor, failure));
                    if (selected) {
                        state.report.actual = options.kind;
                        state.report.state = DenoiseState::ready;
                    } else {
                        state.report.state = DenoiseState::unavailable;
                        state.report.failure = std::move(failure);
                    }
                }
            }
            if (options.enabled && state.processor && state.report.actual &&
                state.report.state != DenoiseState::failed && state.applicable) {
                if (state.sampling) {
                    if (!state.sampling->wait_for(0) || !state.synchronization->wait_for(0)) {
                        operation_failure = {
                            "denoise_incomplete", "Frame slot reused before external GPU work completed"};
                        return false;
                    }
                    state.sampling->restart();
                    state.synchronization->restart();
                } else {
                    state.sampling = std::make_unique<vulkan::CommandBatch>(context);
                    state.synchronization = std::make_unique<vulkan::CommandBatch>(context);
                }
                if (!state.timestamps && context->info().timestamp_valid_bits) {
                    state.timestamps = std::make_unique<vulkan::TimestampIntervals>(context, 3);
                }
                sampling_commands = state.sampling->commands();
                denoise = &state;
            }
        }
        // 不同提交的 GPU 区域须按实际执行顺序登记，不能让后提交的显示命令包围先提交的采样区域。
        std::optional<vulkan::GpuScope> gpu_frame;
        if (!denoise) {
            gpu_frame.emplace(*context, commands, "Render::Frame");
        }
        if (!record_uploads(sampling_commands, slot, operation_failure)) {
            return false;
        }

        view.frame.model = scene->display_model;
        view.frame.model_direction = render::SceneFrame{}.model_direction;
        if (rotation) {
            for (std::size_t c = 0; c < 4; ++c) {
                for (std::size_t r = 0; r < 4; ++r) {
                    float value = 0;
                    for (std::size_t k = 0; k < 4; ++k) {
                        value += (*rotation)[k * 4 + r] * scene->display_model[c * 4 + k];
                    }
                    view.frame.model[c * 4 + r] = value;
                }
            }
            for (std::size_t c = 0; c < 3; ++c) {
                for (std::size_t r = 0; r < 3; ++r) {
                    view.frame.model_direction[c][r] = (*rotation)[c * 4 + r];
                }
            }
        }
        if (slot >= view.frame_executions.size()) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Frame slot is outside the material viewport"};
            return false;
        }
        auto &execution = *view.frame_executions[slot];
        view.frame.view_projection = view_projection;
        view.frame.inverse_view_projection = inverse;
        if (pose &&
            (pose->joints.size() != scene->reference_joints.size() ||
                pose->skeleton.joints.size() != scene->skeleton.joints.size() ||
                pose->skeleton.bones.size() != scene->skeleton.bones.size())) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-viewport.current_pose_differs_from_prepared_geometry_topology")};
            return false;
        }
        if (!execution.write_buffer(view.joints_buffer,
                std::as_bytes(std::span(pose ? pose->joints : scene->reference_joints)),
                operation_failure)) {
            return false;
        }
        if (!view.skin_frame_control.empty()) {
            const std::uint32_t animated = pose ? 1 : 0;
            if (!execution.write_buffer(
                    view.skin_frame_control, std::as_bytes(std::span(&animated, 1)), operation_failure)) {
                return false;
            }
        }

        const auto &skeleton = pose ? pose->skeleton : scene->skeleton;
        if (display_flags & display_skeleton) {
            // 每个关节一个实例，非根关节各有一个父子段，包括零长段。只改当前帧副本。
            const auto roots = skeleton.joints.size() - skeleton.bones.size();
            const float opacity =
                snapshot.display_flags & display_skeleton ? std::clamp(snapshot.bone_opacity, 0.F, 1.F) : 0.F;
            std::vector<SceneInstance> instances;
            const auto upload =
                [&](const std::string &buffer, const std::vector<SceneInstance> &source, std::size_t first) {
                if (buffer.empty()) {
                    return true;
                }
                instances.assign(source.begin(), source.end());
                for (std::size_t i = 0; i < instances.size(); ++i) {
                    // 骨骼着色器用法线列的空闲 w 分量传递不透明度与选中标志。
                    instances[i].normal_columns[1][3] = opacity;
                    instances[i].normal_columns[2][3] = snapshot.selected_bone == first + i ? 1.F : 0.F;
                }
                return execution.write_buffer(buffer, std::as_bytes(std::span(instances)), operation_failure);
            };
            if (!upload(view.skeleton_joints_buffer, skeleton.joints, 0) ||
                !upload(view.skeleton_bones_buffer, skeleton.bones, roots)) {
                return false;
            }
        }
        std::copy(eye.begin(), eye.end(), view.frame.camera_exposure.begin());
        view.frame.camera_exposure[3] = lighting.exposure;
        view.frame.light_count[0] = lighting.count;
        view.frame.water_sunlight = {};
        if (view.technique == Technique::forward) {
            view.frame.light_count[3] = lighting.map_directional_lighting ? 1u : 0u;
            if (mode == SurfaceMode::lit && lighting.material_view == 0 && lighting.map_directional_lighting &&
                lighting.water_sunlight) {
                const auto &sun = *lighting.water_sunlight;
                if (sun.radius_radians) {
                    const float radius = *sun.radius_radians;
                    view.frame.water_sunlight =
                        {std::sin(radius), std::cos(radius), std::tan(radius), sun.smoothness_scale};
                } else {
                    view.frame.water_sunlight = {-1.0f, 0.0f, 0.0f, sun.smoothness_scale};
                }
            }
        }
        view.frame.map_environment[1] = lighting.map_spot_lighting ? 1.0f : 0.0f;
        view.frame.map_environment[3] = lighting.map_baked_lighting
            ? float((lighting.map_baked_volumes ? 1u : 0u) | (lighting.map_surface_lightmap ? 2u : 0u))
            : 0.0f;
        view.frame.environment[0] = lighting.environment_rotation;
        view.frame.environment[1] =
            view.has_environment && lighting.environment_enabled ? lighting.environment_strength : 0;
        view.frame.environment[2] =
            view.has_environment && lighting.environment_enabled && lighting.environment_background ? 1.f : 0.f;
        view.frame.viewport[3] = static_cast<std::uint32_t>(mode) | (lighting.environment_illumination ? 0u : 256u);
        const auto frame_ordinal =
            std::accumulate(view.recorded_frames.begin(), view.recorded_frames.end(), std::uint64_t{});
        const auto *sky_region = select_sky_region(scene->sky_regions, scene->display_model, eye);
        // 当前 pass 录制完整视口，原点为实际 (0,0)；序号只统计本视图已成功的 record 调用。
        view.frame.frame_sequence = {static_cast<std::uint32_t>(frame_ordinal),
            static_cast<std::uint32_t>(frame_ordinal >> 32),
            snapshot.collision_selection,
            snapshot.map_sky_atlas_override.value_or(sky_region ? sky_region->atlas.value_or(UINT32_MAX) : 0)};
        if (snapshot.map_sky_sample) {
            view.frame.map_environment[0] = *snapshot.map_sky_sample;
        }
        const auto map_weather = snapshot.map_surface_weather.value_or(prepared_surface_weather);
        if (view.technique == Technique::forward) {
            view.frame.map_weather[0] = map_weather[0];
            view.frame.map_weather[1] = map_weather[1];
            view.frame.map_time[1] = map_weather[2];
        }
        view.frame.map_weather[2] =
            view.technique == Technique::forward && std::isfinite(snapshot.map_time_seconds)
            ? static_cast<float>(std::fmod(snapshot.map_time_seconds, 43200.0))
            : 0.f;
        view.frame.map_environment_gain[0] = snapshot.map_cloud_directional_gain.value_or(-1.f);
        view.frame.map_environment_gain[1] = lighting.map_surface_lightmap_scale.value_or(1.f);
        view.frame.map_environment_gain[2] = view.map_sky_irradiance && lighting.map_sky_irradiance &&
                lighting.map_baked_lighting && mode == SurfaceMode::lit
            ? 1.f
            : 0.f;
        view.frame.map_environment_gain[3] = view.frame.map_environment_gain[2] > 0.f &&
                view.map_sky_irradiance->blocks && lighting.map_sky_irradiance_blocks
            ? 1.f
            : 0.f;
        const auto map_time = static_cast<float>(snapshot.map_time_seconds);
        const auto material_time = static_cast<float>(snapshot.material_time_seconds);
        view.frame.map_time[0] = std::isfinite(map_time) ? map_time : 0.0f;
        view.frame.map_time[2] = std::isfinite(material_time) ? material_time : 0.0f;
        view.frame.environment[3] = mode == render::SurfaceMode::wire ? 7.f
            : mode == render::SurfaceMode::unlit                      ? 1.f
                                                                      : float(lighting.material_view);
        if (!execution.write_buffer(view.lights_buffer, std::as_bytes(std::span(lighting.lights)), operation_failure)) {
            return false;
        }

        const std::array<float, 4> exposure{lighting.exposure, mode == render::SurfaceMode::lit ? 1.f : 0.f, 0, 0};
        if (!execution.write_buffer(view.exposure_buffer, std::as_bytes(std::span(exposure)), operation_failure)) {
            return false;
        }

        qcodex::render::VisibilityView visibility_view_value_input_value;
        if (!render::visibility_view(view_projection,
                view.frame.model,
                eye,
                visibility_view_value_input_value,
                operation_failure,
                manual_lod)) {
            return false;
        }
        auto visibility_view_value = std::move(visibility_view_value_input_value);
        view.map_sky_fallback_region.reset();
        view.map_sky_projected_boundary.reset();
        if (view.frame.map_environment_gain[2] > 0.f && !view.map_sky_irradiance_parameters.empty()) {
            const auto &sky = *view.map_sky_irradiance;
            auto params = sky.parameters;
            std::optional<std::uint32_t> region;
            if (sky.view_fallback) {
                const auto &fallback = *sky.view_fallback;
                region = sky_fallback_view_region(fallback, visibility_view_value.source_eye);
                if (region || sky.boundary_projection) {
                    // MP 086e2e27–086e2e46 / SP 0855c67b–0855c69a。原视区超出变体表时读取内联探针。
                    params.fallback = fallback.inline_probe;
                    if (region && sky.uses_state_fallback(*region)) {
                        params.fallback = sky.state_fallback->coefficients;
                    } else if (region && *region < fallback.variants.size()) {
                        params.fallback = fallback.variants[*region];
                    }
                    if (!sky.fallback_dc) {
                        params.depth_and_normal[3] = 1.f;
                    }
                }
            }
            if (sky.boundary_projection) {
                params.boundary = reproject_sky_boundary(*sky.boundary_projection, params.fallback);
            }
            if (!execution.write_buffer(
                    view.map_sky_irradiance_parameters, std::as_bytes(std::span(&params, 1)), operation_failure)) {
                return false;
            }
            view.map_sky_fallback_region = region;
            if (sky.boundary_projection) {
                view.map_sky_projected_boundary = params.boundary;
            }
        }
        if (!view.map_regional_rain_buffer.empty() && snapshot.map_regional_rain) {
            const auto source = std::as_bytes(*snapshot.map_regional_rain);
            auto &upload = view.map_regional_rain_upload;
            if (source.size() > upload.size()) {
                operation_failure = {"invalid_render_input", "Regional rain input exceeds the prepared view capacity"};
                return false;
            }
            const auto tail = std::copy(source.begin(), source.end(), upload.begin());
            std::fill(tail, upload.end(), std::byte{});
            if (!execution.write_buffer(view.map_regional_rain_buffer, upload, operation_failure)) {
                return false;
            }
        }
        if (view.map_reflection_lighting) {
            const bool enabled = lighting.map_reflection_probes && mode == SurfaceMode::lit;
            const auto probes = enabled ? std::span<const MapReflectionProbe>(view.map_reflection_lighting->probes)
                                        : std::span<const MapReflectionProbe>();
            const bool linear_sampling = !view.map_reflection_lighting->surface_ggx;
            const auto baked_modes = static_cast<unsigned>(view.frame.map_environment[3]);
            const bool has_direct_sky = view.frame.map_environment_gain[2] > 0.f &&
                view.map_sky_irradiance->parameters.direct_world != 0;
            const bool has_receiver_irradiance =
                linear_sampling ? (baked_modes & 1u) != 0 || has_direct_sky : baked_modes != 0;
            auto selected = reflection_frame(probes, visibility_view_value, has_receiver_irradiance);
            view.map_reflection_selected = selected.front().indices[3];
            if (linear_sampling) {
                selected.front().indices[3] |= map_reflection_linear_sampling;
            }
            if (!execution.write_buffer(
                    view.map_reflection_buffer, std::as_bytes(std::span(selected)), operation_failure)) {
                return false;
            }
            const auto active = std::span<const MapReflectionProbe>(selected).first(view.map_reflection_selected);
            view.map_reflection_irradiance_limited_selected =
                static_cast<std::uint32_t>(std::ranges::count_if(active, [](const MapReflectionProbe &probe) {
                    return probe.inverse_fade_negative[3] != 0.f;
                }));
        }
        if (view.fixed_visibility &&
            (*view.fixed_visibility != visibility_view_value || !states.empty() || mode != SurfaceMode::lit ||
                display_flags)) {
            operation_failure = {"invalid_render_input", "Frame differs from the fixed forward capture view"};
            return false;
        }
        const qcodex::render::DrawVisibility *read_1;
        if (!view.visibility.update(this->placements, visibility_view_value, read_1, operation_failure, states)) {
            return false;
        }

        view.visible = read_1;
        const auto &visible = *read_1;
        if (view.technique == Technique::path_tracing) {
            // Secondary rays see off-camera objects; retain logical visibility and LOD.
            auto ray_view = visibility_view_value;
            ray_view.cull_frustum = false;
            const qcodex::render::DrawVisibility *ray_visible;
            if (!view.ray_visibility.update(this->placements, ray_view, ray_visible, operation_failure, states)) {
                return false;
            }

            if (!execution.ray_visibility(*ray_visible, operation_failure)) {
                return false;
            }
        }
        if (view.sorted_visibility_revision != view.visibility.revision()) {
            QCODEX_MEASURE_SCOPE(Render::SortDraws);
            std::iota(view.order.begin(), view.order.end(), 0u);
            for (const auto &range : this->view.sort_ranges) {
                std::vector<std::uint32_t> positions;
                for (const auto &e : range) {
                    positions.push_back(e.pass);
                }
                std::sort(positions.begin(), positions.end());
                auto sorted = range;
                const auto distance = [&](const auto &e) {
                    float squared = 0;
                    for (std::size_t a = 0; a < 3; ++a) {
                        float center = e.center[a];
                        if (rotation) {
                            center = (*rotation)[12 + a];
                            for (std::size_t b = 0; b < 3; ++b) {
                                center += (*rotation)[b * 4 + a] * e.center[b];
                            }
                        }
                        const auto delta = center - eye[a];
                        squared += delta * delta;
                    }
                    return squared;
                };
                std::stable_sort(sorted.begin(), sorted.end(), [&](const auto &a, const auto &b) {
                    const bool av = visible.contains(a.geometry, a.instance),
                               bv = visible.contains(b.geometry, b.instance);
                    return av != bv ? av : av && distance(a) > distance(b);
                });
                for (std::size_t i = 0; i < positions.size(); ++i) {
                    view.order[positions[i]] = sorted[i].pass;
                }
            }
            view.sorted_visibility_revision = view.visibility.revision();
        }
        // 网格标识和天气接收标志随视图计划固定，只有高亮随交互改变。
        auto &highlights = view.draw_highlights[slot];
        highlights.resize(view.draw_uniforms.size());
        for (std::size_t i = 0; i < view.draw_uniforms.size(); ++i) {
            const auto &[id, key, projected_weather] = view.draw_uniforms[i];
            const bool highlighted = key < states.size() && states[key].highlighted;
            if (highlights[i] == highlighted) {
                continue;
            }
            render::SceneDrawUniform draw;
            draw.state[0] = highlighted ? 1u : 0u;
            draw.state[1] = key + 1;
            draw.state[2] = projected_weather ? 1u : 0u;
            if (!execution.write_buffer(id, std::as_bytes(std::span(&draw, 1)), operation_failure)) {
                return false;
            }
            highlights[i] = highlighted;
        }
        if (view.path_batch_samples) {
            auto frame = view.frame;
            frame.viewport[2] = 0;
            // 屏幕处理的录制相位不改变路径追踪的线性辐射度历史身份。
            frame.frame_sequence = {};
            // 曝光只参与显示合成，不属于原始线性辐射度历史的身份。
            frame.camera_exposure[3] = 0;
            const auto &joints = pose ? pose->joints : scene->reference_joints;
            const auto equal_bytes = [](const auto &a, const auto &b) {
                return std::ranges::equal(std::as_bytes(std::span(&a, 1)), std::as_bytes(std::span(&b, 1)));
            };
            if (!view.history_valid || view.history_mode != mode || view.history_display_flags != display_flags ||
                view.history_visibility != visibility_view_value || !equal_bytes(frame, view.history_frame) ||
                !equal_bytes(lighting.lights, view.history_lights) || joints != view.history_joints ||
                !std::ranges::equal(states, view.history_states)) {
                std::fill(view.recorded_samples.begin(), view.recorded_samples.end(), 0);
                if (denoise_execution) {
                    ++denoise_execution->generation;
                }
                view.history_frame = frame;
                view.history_lights = lighting.lights;
                view.history_joints = joints;
                view.history_states.assign(states.begin(), states.end());
                view.history_valid = true;
                view.history_mode = mode;
                view.history_display_flags = display_flags;
                view.history_visibility = visibility_view_value;
            }
            view.frame.viewport[2] = view.recorded_samples[slot];
        }
        if (!execution.write_buffer(view.frame_uniform, std::as_bytes(std::span(&view.frame, 1)), operation_failure)) {
            return false;
        }

        if (!view.camera_composition_frame_uniform.empty()) {
            view.camera_composition_frame = view.frame;
            view.camera_composition_frame.light_count[2] = 4u;
            if (!execution.write_buffer(view.camera_composition_frame_uniform,
                    std::as_bytes(std::span(&view.camera_composition_frame, 1)),
                    operation_failure)) {
                return false;
            }
        }
        qcodex::render::PassStatistics stats;
        const auto batch_samples =
            snapshot.maximum_path_samples == 0 && view.path_batch_samples && view.recorded_samples[slot] == 0
            ? 1u
            : std::min(view.path_batch_samples, snapshot.maximum_path_samples);
        if (denoise) {
            const auto samples = view.recorded_samples[slot] + batch_samples;
            const auto now = std::chrono::steady_clock::now();
            const bool cached = denoise->result_generation == denoise_execution->generation &&
                denoise->report.state == DenoiseState::complete;
            const bool final = samples >= snapshot.path_sample_target && denoise->report.samples < samples;
            const bool update = !cached ||
                (samples > denoise->report.samples &&
                    (final || now - denoise->last_update >= std::chrono::milliseconds(200)));
            if (denoise->timestamps) {
                denoise->timestamps->reset(sampling_commands);
                denoise->timestamps->begin(sampling_commands, 0);
            }
            if (!execution.record(sampling_commands,
                    stats,
                    operation_failure,
                    view.order,
                    &visible,
                    mode,
                    display_flags,
                    batch_samples,
                    PassRecordPart::sampling,
                    update)) {
                return false;
            }
            if (denoise->timestamps) {
                denoise->timestamps->end(sampling_commands, 0);
                denoise->timestamps->begin(sampling_commands, 1);
            }
            denoise->timed_filter = update;
            VkSemaphore ready = VK_NULL_HANDLE;
            bool processed = cached;
            if (update) {
                if (!execution.external_buffer_access(
                        sampling_commands, denoise_execution->buffer, true, operation_failure)) {
                    return false;
                }
                denoise->sampling->submit(VK_NULL_HANDLE, denoise->processor->input_ready());
                const auto started = std::chrono::steady_clock::now();
                diagnostics::Failure denoise_failure;
                processed = denoise->processor->enqueue(denoise_failure);
                ready = processed ? denoise->processor->output_ready() : VK_NULL_HANDLE;
                if (!processed) {
                    // 仅在失败边界结清外部工作；正常交互不等待 CPU 或读回像素。
                    denoise->sampling->wait_for(UINT64_MAX);
                    denoise->processor.reset();
                    denoise->report.state = DenoiseState::failed;
                    denoise->report.failure = std::move(denoise_failure);
                } else {
                    denoise->report.state = DenoiseState::queued;
                    denoise->result_generation = denoise_execution->generation;
                }
                denoise->report.samples = samples;
                denoise->last_update = now;
                denoise->report.enqueue_ns =
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started)
                        .count();
                if (!execution.external_buffer_access(
                        denoise->synchronization->commands(), denoise_execution->buffer, false, operation_failure)) {
                    return false;
                }
            } else {
                denoise->sampling->submit();
            }
            if (denoise->timestamps) {
                denoise->timestamps->end(denoise->synchronization->commands(), 1);
            }
            denoise->synchronization->submit(ready);
            if (denoise->timestamps) {
                denoise->timestamps->begin(commands, 2);
            }
            gpu_frame.emplace(*context, commands, "Render::Display");
            PassStatistics display;
            if (!execution.record(commands,
                    display,
                    operation_failure,
                    view.order,
                    &visible,
                    mode,
                    display_flags,
                    batch_samples,
                    PassRecordPart::display,
                    processed)) {
                return false;
            }
            stats.draw_calls += display.draw_calls;
            stats.triangles += display.triangles;
            stats.compute_dispatches += display.compute_dispatches;
            if (denoise->timestamps) {
                denoise->timestamps->end(commands, 2);
            }
        } else if (!execution.record(
                       commands, stats, operation_failure, view.order, &visible, mode, display_flags, batch_samples)) {
            return false;
        }
        stats.denoise = denoise_report(slot);
        stats.denoise.requested =
            snapshot.denoise.value_or(denoise_execution ? denoise_execution->preferences : DenoiseOptions{}).kind;
        if (!execution.image_access(commands,
                view.output,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                operation_failure)) {
            return false;
        }

        if (view.path_batch_samples && !(display_flags & display_facing) &&
            (mode == SurfaceMode::lit || mode == SurfaceMode::unlit)) {
            view.recorded_samples[slot] += batch_samples;
            stats.recorded_samples = view.recorded_samples[slot];
        }
        if (view.has_water_sun_history) {
            if (view.water_sun_history_eye != eye) {
                view.water_sun_history_eye = eye;
                // 原默认档最远层每次更新 2×2 子格中的一个样本，移动后新进入的组需要四次更新。
                view.water_sun_history_updates_remaining = 4;
            }
            if (view.water_sun_history_updates_remaining) {
                --view.water_sun_history_updates_remaining;
            }
            stats.water_sun_history_updates_remaining = view.water_sun_history_updates_remaining;
        }
        ++view.recorded_frames[slot];
        view.recorded_commands[slot] = commands;
        operation_output = std::move(stats);
        return true;
    }
} // namespace qcodex::render
