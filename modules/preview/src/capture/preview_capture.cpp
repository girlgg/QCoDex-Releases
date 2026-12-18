#include <qcodex/preview/headless_submission.hpp>
#include <stdexcept>
#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
// Explicit capture uses the shared renderer.
#include <qcodex/preview/capture.hpp>
#include "performance.hpp"
#include "capture_report.hpp"
#include "capture_geometry.hpp"
#include "raw_outputs.hpp"
#include <qcodex/render/device_cache.hpp>
#include <qcodex/render/environment_input.hpp>
#include <qcodex/pipeline/scene_resources.hpp>
#include <bit>
#include <qcodex/preview/scene_preparation.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/prepared_scene.hpp>
#include <qcodex/preview/lighting.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include "vector.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <numbers>
#include <numeric>

namespace qcodex::preview {

    render::SceneLighting default_capture_lighting(const pipeline::SceneGeometry &geometry) {
        render::SceneLighting out;
        if (geometry.map_scene) {
            return out;
        }
        diagnostics::Failure failure;
        const auto y_up = geometry.source_up_axis == asset::SourceUpAxis::positive_y;
        if (!prepare_lighting(default_lighting().rigs.front(), y_up, out, failure)) {
            diagnostics::fatal("Invalid built-in lighting");
        }
        return out;
    }

    bool prepare_capture_environment(const CaptureSettings &options,
        std::shared_ptr<memory::Budget> cpu,
        render::SceneLighting &lighting,
        render::EnvironmentInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        render::EnvironmentInput environment;
        if (options.environment) {
            qcodex::render::EnvironmentInput read_3;
            if (!render::load_environment(options.environment->path, cpu, read_3, operation_failure, stop)) {
                return false;
            }
            environment = std::move(read_3);
            lighting.environment_enabled = true;
            lighting.environment_background = options.environment->background;
            lighting.environment_rotation = options.environment->rotation;
            lighting.environment_strength = options.environment->strength;
        } else if (options.background) {
            auto data = std::make_shared<render::Environment>();
            data->background.width = data->background.height = 1;
            const auto append = [](render::EnvironmentMip &mip, float v) {
                const auto bits = render::environment_half(v);
                mip.rgba16.push_back(std::byte(bits & 255));
                mip.rgba16.push_back(std::byte(bits >> 8));
            };
            for (const auto v : *options.background) {
                append(data->background, std::round(v * 255) / 255);
            }
            append(data->background, 1);
            render::EnvironmentMip black;
            black.width = black.height = 1;
            for (int i = 0; i < 3; ++i) {
                append(black, 0);
            }
            append(black, 1);
            data->specular.push_back(std::move(black));
            environment.environment = std::move(data);
            lighting.environment_enabled = lighting.environment_background = true;
            lighting.environment_strength = 1;
            lighting.environment_illumination = false;
        }
        operation_output = std::move(environment);
        return true;
    }

    namespace {
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point from) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count());
        }
        std::map<std::string, capture_records::Lane, std::less<>> job_statistics(
            const std::array<jobs::LaneStatistics, 4> &lanes) {
            constexpr std::array names = {"io", "cpu", "backend", "resource"};
            std::map<std::string, capture_records::Lane, std::less<>> result;
            for (std::size_t n = 0; n < lanes.size(); ++n) {
                const auto &s = lanes[n];
                result[names[n]] = {s.submitted,
                    s.completed,
                    s.succeeded,
                    s.failed,
                    s.cancelled,
                    s.queue_full,
                    s.stopping_rejections,
                    s.wait_ns,
                    s.execute_ns,
                    s.queued,
                    s.running};
            }
            return result;
        }
        capture_records::Compilation compilation_statistics(const shader::CompilationStatistics &s) {
            return {s.maximum,
                s.active,
                s.peak_active,
                s.admitted,
                s.cache_hits,
                s.cache_misses,
                s.coalesced_waits,
                s.tracked_entries,
                s.retired_keys,
                s.completed,
                s.failed,
                s.cancelled,
                s.admission_wait_ns,
                s.shared_wait_ns,
                s.compile_ns,
                s.retained_bytes,
                s.disk_hits,
                s.disk_misses,
                s.disk_invalid,
                s.disk_writes,
                s.disk_write_failures,
                s.disk_read_ns,
                s.disk_write_ns};
        }
        capture_records::DeviceCache device_statistics(const render::DeviceCacheStatistics &value) {
            const auto counters = [](const render::NativeCacheStatistics &s) -> capture_records::Cache {
                return {s.hits,
                    s.misses,
                    s.builds,
                    s.failed,
                    s.cancelled,
                    s.waits,
                    s.build_ns,
                    s.wait_ns,
                    s.retired,
                    s.entries,
                    s.pending};
            };
            return {
                counters(value.shaders), counters(value.programs), counters(value.graphics), counters(value.compute)};
        }
        diagnostics::Failure invalid(localization::Text text) {
            return diagnostics::Failure{"invalid_capture_settings", text};
        }
        bool inspection(
            const PreparedGeometry &prepared, capture_records::Inspection &output, diagnostics::Failure &failure) {
            auto converted = describe_geometry(prepared);
            std::set<std::string> categories;
            const auto count = converted.material_mesh_count;
            if (!count) {
                categories.insert("no_geometry_declared");
            }
            if (converted.material_failures) {
                categories.insert("conversion_failed");
            }
            if (prepared.materials) {
                for (const auto &mesh : prepared.materials->meshes) {
                    if (!mesh.placements.empty() && mesh.diagnostic) {
                        categories.insert(mesh.diagnostic->code);
                    }
                }
            }
            if (prepared.images && !prepared.images->diagnostics.empty()) {
                categories.insert("dependency_missing");
            }
            std::string text;
            if (!geometry_description_json(converted, text, failure)) {
                return false;
            }
            output = {glz::raw_json{std::move(text)}, categories.empty(), {categories.begin(), categories.end()}};
            return true;
        }
        const render::Matrix &matrix(const render::Matrix &value) {
            return value;
        }
        bool isolated_bounds(const pipeline::SceneGeometry &geometry,
            std::optional<std::array<Vector3, 2>> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Vector3 low(INFINITY, INFINITY, INFINITY), high(-INFINITY, -INFINITY, -INFINITY);
            bool any = false;
            const auto &display = geometry.display_model;
            for (const auto &mesh : geometry.meshes) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (mesh.vertices.empty() || mesh.indices.empty()) {
                    continue;
                }
                Vector3 local_low(INFINITY, INFINITY, INFINITY), local_high(-INFINITY, -INFINITY, -INFINITY);
                for (std::size_t n = 0; n < mesh.vertices.size(); ++n) {
                    if ((n & 4095) == 0) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    for (int axis = 0; axis < 3; ++axis) {
                        const auto value = mesh.vertices[n].position[axis];
                        local_low[axis] = std::min(local_low[axis], value);
                        local_high[axis] = std::max(local_high[axis], value);
                    }
                }
                for (const auto &instance : mesh.placements->values()) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto transform = render::multiply(display, instance.transform);
                    for (unsigned corner = 0; corner < 8; ++corner) {
                        const auto point = render::transform_point(transform,
                            {corner & 1 ? local_high.x() : local_low.x(),
                                corner & 2 ? local_high.y() : local_low.y(),
                                corner & 4 ? local_high.z() : local_low.z()});
                        for (int axis = 0; axis < 3; ++axis) {
                            low[axis] = std::min(low[axis], point[axis]);
                            high[axis] = std::max(high[axis], point[axis]);
                        }
                        any = true;
                    }
                }
            }
            operation_output = any ? std::optional{std::array{low, high}} : std::nullopt;
            return true;
        }
    } // namespace
    bool validate_capture_settings(std::string_view text, diagnostics::Failure &operation_failure) {
        if (CaptureSettings validated_value; !read_capture_settings(text, validated_value, operation_failure)) {
            return false;
        }
        return true;
    }
    bool performance_compilation_settings(
        std::string_view text, CompilationOptions &output, diagnostics::Failure &failure) {
        performance::Configuration config;
        if (!performance::read(text, config, failure)) {
            return false;
        }
        output = {config.cpu_workers, config.backend_workers};
        return true;
    }
    bool inspect_preview(const preview::Snapshot &snapshot,
        const pipeline::Pipeline &backend,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!preview::verify_source(snapshot.source, operation_failure)) {
            return false;
        }

        const auto started = Clock::now();
        CaptureMaterialReport material_report;
        PreparedGeometry prepared;
        if (!prepare_capture_geometry(
                snapshot, backend, {}, nullptr, material_report, prepared, operation_failure, stop)) {
            return false;
        }
        capture_records::Inspection report;
        if (!inspection(prepared, report, operation_failure)) {
            return false;
        }
        if (!preview::verify_source(snapshot.source, operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        return capture_records::write(glz::merge{report,
                                          glz::obj{"timings",
                                              glz::obj{"conversion_ns", elapsed(started)},
                                              "gpu",
                                              glz::obj{"status", "not_requested"}}},
            operation_output,
            operation_failure);
    }
    namespace {
        bool capture_scene(const preview::Snapshot *snapshot,
            PreparedGeometry prepared,
            std::string material_report_json,
            std::vector<CaptureMaterialSources> material_sources,
            std::vector<std::shared_ptr<const materials::Instance>> raw_owners,
            std::string display_name,
            const CaptureSettings &options,
            std::uint64_t conversion_ns,
            const std::filesystem::path &output,
            const FramePublisher &publisher,
            const catalog::Service *service,
            const pipeline::Pipeline &backend,
            std::shared_ptr<shader::CompilerCache> compilation,
            jobs::Executor &jobs,
            bool validation,
            CaptureResult &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::shared_ptr<vulkan::Context> context,
            std::string_view sampling,
            std::shared_ptr<const asset::SourceAnimation> animation,
            std::shared_ptr<render::DeviceCache> device_programs,
            const std::function<bool(diagnostics::Failure &)> &verify) try {
            std::optional<performance::Configuration> config;
            if (!sampling.empty()) {
                if (!snapshot) {
                    operation_failure = invalid("Performance sampling requires an asset-backed capture");
                    return false;
                }
                performance::Configuration parsed;
                if (!performance::read(sampling, parsed, operation_failure)) {
                    return false;
                }
                config = std::move(parsed);
            }
            if (config && options.technique != render::Technique::forward && config->samples != 1) {
                operation_failure =
                    invalid("The selected render technique requires msaa_samples=1 for performance sampling");
                return false;
            }
            if (config && options.temporal_frames) {
                operation_failure = invalid("Performance sampling controls its own frame sequence");
                return false;
            }
            if (options.raw_outputs && config) {
                operation_failure = invalid(
                    localization::message("message.preview-capture.performance_sampling_cannot_capture_raw_outputs"));
                return false;
            }
            const VkExtent2D extent = config ? VkExtent2D{config->width, config->height}
                                             : VkExtent2D{options.width ? options.width : options.edge,
                                                   options.height ? options.height : options.edge};
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!verify(operation_failure)) {
                return false;
            }

            const auto jobs_before = jobs.statistics();
            const auto compilation_before = compilation->statistics();
            std::map<std::string, std::optional<std::uint64_t>, std::less<>> timings{{"conversion_ns", conversion_ns}};
            if (!prepared.scene || !prepared.images || !prepared.geometry) {
                operation_failure = diagnostics::Failure{"geometry_unavailable", "Capture has no prepared scene"};
                return false;
            }
            Vector3 low(INFINITY, INFINITY, INFINITY), high(-INFINITY, -INFINITY, -INFINITY);
            if (prepared.geometry->bounds) {
                for (int a = 0; a < 3; ++a) {
                    low[a] = (*prepared.geometry->bounds)[0][a];
                    high[a] = (*prepared.geometry->bounds)[1][a];
                }
            }

            std::optional<std::array<Vector3, 2>> selected_bounds;
            if (options.only_material && (!options.center || !options.radius)) {
                std::optional<std::array<Vector3, 2>> read_2;
                if (!isolated_bounds(*prepared.scene, read_2, operation_failure, stop)) {
                    return false;
                }
                selected_bounds = std::move(read_2);
            }
            if (selected_bounds) {
                low = (*selected_bounds)[0];
                high = (*selected_bounds)[1];
            }
            if (!std::isfinite((high - low).length())) {
                operation_failure = diagnostics::Failure{"geometry_unavailable",
                    qcodex::localization::message("message.preview-capture.capture_has_no_finite_view_bounds")};
                return false;
            }
            auto center = (low + high) * .5f;
            auto radius = (high - low).length() * .5f;
            const bool local = prepared.map_focus && !options.only_material && !options.center && !options.radius &&
                !options.eye && !options.up;
            if (local) {
                center = Vector3(prepared.map_focus->center);
                radius = prepared.map_focus->radius;
            }
            if (radius <= 0) {
                radius = 1;
            }
            const auto &display = prepared.scene->display_model;
            if (options.center) {
                center = Vector3(render::transform_point(display, *options.center));
            }
            if (options.radius) {
                radius =
                    Vector3{display[0] * *options.radius, display[1] * *options.radius, display[2] * *options.radius}
                        .length();
            }
            if (!std::isfinite(radius) || radius <= 0) {
                operation_failure = invalid(
                    qcodex::localization::message("message.preview-capture.capture_model_radius_is_not_representable"));
                return false;
            }
            render::CameraClipping clipping;
            if (!capture_clipping(
                    options, *prepared.scene, *prepared.geometry, center.values, clipping, operation_failure)) {
                return false;
            }
            std::array<float, 3> eye_direction, up;
            if (!capture_camera_directions(
                    options, prepared.scene->source_up_axis, eye_direction, up, operation_failure)) {
                return false;
            }
            if (local) {
                eye_direction = up[1] != 0 ? std::array{0.f, 0.f, 1.f} : std::array{0.f, 1.f, 0.f};
            }
            const auto eye = center +
                Vector3(eye_direction).normalized() *
                    render::camera_frame_distance(float(extent.width) / float(extent.height),
                        radius,
                        clipping.near_plane,
                        options.lens.vertical_fov_degrees);
            const auto view = render::look_at(eye.values, center.values, up);
            if (!capture_clipping(
                    options, *prepared.scene, *prepared.geometry, eye.values, clipping, operation_failure)) {
                return false;
            }
            const auto vp = render::multiply(
                render::preview_projection(
                    float(extent.width) / float(extent.height), clipping, options.lens.vertical_fov_degrees),
                view);
            const auto inverted = render::inverse(vp);
            if (!inverted) {
                operation_failure = invalid(
                    qcodex::localization::message("message.preview-capture.capture_camera_matrix_is_not_invertible"));
                return false;
            }
            const auto &inverse = *inverted;
            std::vector<capture_records::Visibility> isolated_visibility;
            if (options.only_material) {
                qcodex::render::VisibilityView selection;
                if (!render::visibility_view(matrix(vp),
                        prepared.scene->display_model,
                        {eye.x(), eye.y(), eye.z()},
                        selection,
                        operation_failure)) {
                    return false;
                }
                std::map<const render::InstanceSet *, render::InstanceVisibility> sets;
                for (const auto &mesh : prepared.scene->meshes) {
                    const auto [entry, inserted] = sets.try_emplace(mesh.placements.get());
                    if (inserted) {
                        mesh.placements->visible_ranges(selection, entry->second);
                    }
                    std::vector<std::uint64_t> levels;
                    for (const auto &ranges : entry->second.levels) {
                        std::uint64_t count = 0;
                        for (const auto &range : ranges) {
                            count += range.end - range.begin;
                        }
                        levels.push_back(count);
                    }
                    isolated_visibility.push_back({mesh.mesh, mesh.lod_level, std::move(levels)});
                }
            }
            auto lighting = default_capture_lighting(*prepared.scene);
            lighting.map_spot_lighting = options.map_spot_lighting && !options.lights;
            lighting.map_baked_lighting = options.map_baked_lighting;
            lighting.map_reflection_probes = options.map_reflection_probes;
            lighting.map_sky_irradiance = options.map_sky_irradiance;
            lighting.map_sky_irradiance_blocks = options.map_sky_irradiance_blocks;
            lighting.map_baked_volumes = options.map_baked_volumes;
            lighting.map_surface_lightmap = options.map_surface_lightmap;
            lighting.exposure = options.exposure;
            lighting.material_view = options.view;
            const auto replay = options.map_environment_state
                ? prepared.scene->environment_replay(*options.map_environment_state)
                : std::nullopt;
            if (options.map_environment_state && !replay) {
                operation_failure = {
                    "map_environment_state_unavailable", "Requested original environment state is not bound"};
                return false;
            }
            const auto state_a = options.map_environment_state.value_or(0);
            pipeline::SkyIrradianceTransitionReplay sky_transition;
            if (options.map_sky_irradiance_fallback_transition &&
                !prepared.scene->replay_sky_irradiance_transition(
                    state_a, *options.map_sky_irradiance_fallback_transition, sky_transition, operation_failure)) {
                return false;
            }
            lighting.map_surface_lightmap_scale = prepared.scene->surface_lightmap_scale(state_a);
            const auto fog_state = options.map_atmospheric_fog_state.value_or(0);
            if (fog_state > prepared.scene->atmospheric_fog_states.size()) {
                operation_failure = {
                    "map_atmospheric_fog_state_unavailable", "Requested original atmospheric fog state is not bound"};
                return false;
            }
            const auto active_fog = prepared.scene->fog_for_state(fog_state);
            const auto map_region =
                replay ? replay->row : prepared.scene->map_environment_row({eye.x(), eye.y(), eye.z()});
            const bool map_directional = !options.lights && options.map_directional_lighting &&
                prepared.scene->apply_map_directional_light(map_region, lighting);
            if (options.lights) {
                lighting.lights = {};
                lighting.sun_light = options.sun_light;
                lighting.count = std::uint32_t(options.lights->size());
                std::copy(options.lights->begin(), options.lights->end(), lighting.lights.begin());
            }
            render::EnvironmentInput environment;
            const auto environment_started = Clock::now();
            render::EnvironmentInput prepared_environment;
            if (!prepare_capture_environment(
                    options, jobs.memory_budget(), lighting, prepared_environment, operation_failure, stop)) {
                return false;
            }
            environment = std::move(prepared_environment);
            timings["environment_ns"] = elapsed(environment_started);
            capture_records::Report report;
            report.display_name = display_name;
            report.actual_pipeline = pipeline::name(prepared.scene->pipeline->kind());
            report.model_format = prepared.scene->model_format;
            report.installation_candidate =
                prepared.scene->installation_candidate.empty() ? "unknown" : prepared.scene->installation_candidate;
            report.effective_changelist = prepared.scene->effective_changelist;
            if (snapshot) {
                report.source_variant = snapshot->source.index();
            }
            report.view.edge = options.edge;
            report.view.material_view = capture_views[options.view];
            report.view.display_flags = options.flags;
            report.view.exposure = options.exposure;
            report.view.map_environment_state = options.map_environment_state;
            report.view.eye = {eye.x(), eye.y(), eye.z()};
            report.view.near_clip_meters = options.lens.near_meters;
            report.view.vertical_fov_degrees = options.lens.vertical_fov_degrees;
            report.view.near_clip_display = clipping.near_plane;
            report.view.far_clip_display = clipping.far_plane;
            report.material_inputs = glz::raw_json{std::move(material_report_json)};
            std::string capture_settings_text;
            if (!capture_settings_json(options, capture_settings_text, operation_failure)) {
                return false;
            }
            report.capture_settings = glz::raw_json{std::move(capture_settings_text)};
            report.view.framing = {local               ? "map_focus"
                    : selected_bounds                  ? "isolated_material"
                    : options.center && options.radius ? "explicit"
                                                       : "document",
                {center.x(), center.y(), center.z()},
                radius,
                options.center.has_value(),
                options.radius.has_value()};
            if (options.only_material) {
                report.view.isolated_visibility = std::move(isolated_visibility);
            }
            report.lighting.count = lighting.count;
            report.lighting.explicit_lights = options.lights.has_value();
            report.lighting.sun_light = lighting.sun_light;
            report.lighting.map_directional_reference = map_directional;
            if (map_directional) {
                report.lighting.map_directional_emits =
                    std::ranges::any_of(lighting.lights.front().radiance, [](float channel) {
                    return channel > 0.0f;
                });
            }
            if (!prepared.scene->map_directional_light_rows.empty()) {
                report.lighting.map_directional_region = map_region;
                report.lighting.map_directional_selector =
                    prepared.scene->map_directional_light_rows[map_region].selector;
            }
            report.view.model_matrix = prepared.scene->display_model;
            for (std::uint32_t n = 0; n < lighting.count; ++n) {
                const auto &light = lighting.lights[n];
                report.lighting.lights.push_back({light.source, light.axis_u, light.axis_v, light.radiance});
            }
            if (environment.environment) {
                const auto &e = *environment.environment;
                capture_records::Environment description;
                description.kind = options.background ? "linear_background"
                    : environment.path                ? "external_hdr"
                                                      : "bundled_studio_hdr";
                if (environment.path) {
                    std::string path_text;
                    if (!io::encode_path(*environment.path, path_text, operation_failure)) {
                        return false;
                    }
                    description.path = std::move(path_text);
                }
                description.source_bytes = e.source_bytes;
                description.source_sha256 = e.source_sha256;
                description.width = e.background.width;
                description.height = e.background.height;
                for (const auto &mip : e.specular) {
                    description.specular_mips.push_back({mip.width, mip.height, mip.rgba16.size()});
                }
                description.rotation_radians = lighting.environment_rotation;
                description.strength = lighting.environment_strength;
                description.show_background = lighting.environment_background;
                report.environment = std::move(description);
            }
            report.view.width = extent.width;
            report.view.height = extent.height;
            report.view.msaa_samples = options.technique != render::Technique::forward ? 1u
                : config                                                               ? config->samples
                                                                                       : 4u;
            if (config) {
                report.view.edge.reset();
            }
            const bool reused = bool(context);
            auto log = context ? context->validation_log() : std::make_shared<vulkan::ValidationLog>();
            const auto first_message = log->messages().size();
            render::RenderedFrame rendered_frame;
            std::vector<render::OutputBytes> raw_bytes;
            std::optional<pipeline::SceneOutputPlan> raw_plan;
            const auto pixels = std::uint64_t(extent.width) * extent.height * 4;
            capture_records::Inspection inspected;
            if (!inspection(prepared, inspected, operation_failure)) {
                return false;
            }
            report.conversion = inspected.conversion;
            report.conversion_ready = inspected.conversion_ready;
            report.categories = inspected.categories;
            report.device_reused = reused;
            // 读回结束后先销毁本次 GPU 批次及执行资源，再读取 validation 消息并发布结果。
            {
                const auto context_started = Clock::now();
                vulkan::Options native;
                native.cpu_memory = jobs.memory_budget();
                native.validation = validation;
                native.validation_log = log;
                if (!context) {
                    context = std::make_shared<vulkan::Context>(native);
                }
                timings["device_ns"] = elapsed(context_started);
                if (!device_programs) {
                    device_programs = std::make_shared<render::DeviceCache>(context);
                }
                if (device_programs->context() != context) {
                    throw std::invalid_argument("Capture cache belongs to another native device");
                }
                const auto device_before = device_programs->statistics();
                const auto &device_info = context->info();
                report.device.name = device_info.name;
                report.device.vendor = device_info.vendor;
                report.device.device = device_info.device;
                std::copy(device_info.uuid.begin(), device_info.uuid.end(), report.device.uuid.begin());
                report.device.api_version = device_info.api_version;
                report.device.ray_query = device_info.rays.ray_query;
                report.device.acceleration_structure = device_info.rays.acceleration_structure;
                pipeline::SceneView frame;
                frame.technique = options.technique;
                frame.material_display = options.flags & render::display_facing
                    ? pipeline::MaterialDisplay::face_orientation
                    : options.material_display;
                frame.denoise = options.denoise;
                frame.path_batch_samples = std::gcd(options.path_samples, 4u);
                frame.path_max_depth = options.path_max_depth;
                report.technique = render::technique_name(options.technique);
                frame.compilation = compilation;
                frame.device_programs = device_programs;
                frame.environment = environment.environment;
                frame.map_sky_sample = options.map_sky_sample;
                frame.map_environment_replay = replay;
                frame.map_sky_irradiance_fallback_override = sky_transition.resources;
                frame.map_sky = options.map_sky;
                frame.map_color_grade = options.map_color_grade;
                frame.map_veil = options.map_veil;
                frame.auto_exposure = options.auto_exposure;
                frame.map_local_exposure = options.map_local_exposure;
                frame.map_atmospheric_fog = options.map_atmospheric_fog;
                frame.map_atmospheric_fog_state = fog_state;
                frame.map_water_coverage = options.map_water_coverage;
                frame.map_water_reflection = options.map_water_reflection;
                frame.map_water_hg_phase = options.map_water_hg_phase;
                frame.map_water_waves = options.map_water_waves;
                frame.map_water_height_normals = options.map_water_height_normals;
                frame.map_water_vertex_foam = options.map_water_vertex_foam;
                frame.map_water_local_foam = options.map_water_local_foam;
                frame.map_water_local_foam_detail = options.map_water_local_foam_detail;
                frame.map_water_thin_film = options.map_water_thin_film;
                frame.map_water_direct_lighting = options.map_water_direct_lighting && options.view == 0;
                frame.map_water_static_sun_shadow = options.map_water_static_sun_shadow;
                frame.shadow_sample_phase = options.shadow_sample_phase;
                frame.shadow_dither = options.shadow_dither;
                frame.spot_shadow_lights = options.spot_shadow_lights;
                frame.screen_occlusion = options.screen_occlusion;
                frame.sun_cascades = options.sun_cascades;
                frame.sun_contact_shadows = options.sun_contact_shadows;
                frame.map_water_moment_sun_shadow = options.map_water_moment_sun_shadow;
                frame.map_water_moment_sun_edge = options.map_water_moment_sun_edge;
                frame.map_water_moment_sun_blend = options.map_water_moment_sun_blend;
                frame.map_water_moment_sun_tile_filter = options.map_water_moment_sun_tile_filter;
                frame.map_water_moment_sun_history = options.map_water_moment_sun_history_frames != 0;
                frame.map_water_moving_normals = options.map_water_moving_normals;
                frame.map_water_wave_time = options.map_water_wave_time;
                frame.map_cloud_shape = options.map_cloud_shape;
                frame.map_cloud_directional_scattering = options.map_cloud_directional_scattering;
                frame.map_static_decals = options.map_static_decals;
                frame.map_surface_weather = options.map_surface_weather;
                frame.map_surface_puddles = options.map_surface_puddles;
                frame.map_nearest_puddle_projection = options.map_nearest_puddle_projection;
                frame.map_nearest_wetness_projection = options.map_nearest_wetness_projection;
                frame.map_nearest_rain_projection = options.map_nearest_rain_projection;
                frame.apply_map_classified_weather = options.map_classified_weather;
                frame.map_classified_weather_secondary_projection = options.map_classified_weather_secondary_projection;
                frame.map_classified_weather_sparse = options.map_classified_weather_sparse;
                frame.map_classified_weather_pixel_occlusion = options.map_classified_weather_pixel_occlusion;
                frame.map_global_wind = options.map_global_wind;
                frame.map_weather_row = options.map_weather_row;
                const auto timed_weather_phase = options.map_weather_time
                    ? prepared.scene->weather_phase_for_time(frame.map_weather_row, *options.map_weather_time)
                    : std::nullopt;
                const auto map_weather_phase =
                    options.map_weather_phase ? options.map_weather_phase : timed_weather_phase;
                frame.map_weather_phase = map_weather_phase.value_or(0.f);
                frame.extent = extent;
                frame.samples = options.technique != render::Technique::forward ? VK_SAMPLE_COUNT_1_BIT
                    : config ? static_cast<VkSampleCountFlagBits>(config->samples)
                             : VK_SAMPLE_COUNT_4_BIT;
                frame.values.camera_exposure = {eye.x(), eye.y(), eye.z(), lighting.exposure};
                frame.capture_output = true;
                frame.continuous_frames = config.has_value() || options.temporal_frames != 0;
                // 不透明样本深度由同一前向帧生成，固定相机可以沿用普通捕获的可见范围。
                const auto states = scene_object_states(prepared);
                const bool scene_depth_only =
                    options.raw_outputs && options.raw_outputs->sample_depth && options.raw_outputs->resources.empty();
                if (prepared.scene->map_scene && frame.technique == render::Technique::forward &&
                    frame.material_display == pipeline::MaterialDisplay::native && options.view == 0 &&
                    states.empty() && !options.flags && (!options.raw_outputs || scene_depth_only) &&
                    !frame.continuous_frames && !animation) {
                    render::VisibilityView fixed;
                    if (!render::visibility_view(matrix(vp), display, eye.values, fixed, operation_failure)) {
                        return false;
                    }
                    frame.fixed_visibility = fixed;
                }
                if (options.raw_outputs) {
                    frame.raw_outputs = pipeline::SceneOutputSelection{raw_owners,
                        options.raw_outputs->resources,
                        options.raw_outputs->sample_depth,
                        options.raw_outputs->max_bytes};
                }
                frame.values.light_count[1] = 1;
                frame.lights.assign(lighting.lights.begin(), lighting.lights.begin() + lighting.count);
                auto staging = std::make_shared<render::StagingBudget>(jobs.memory_budget());
                const auto prepare_viewport = [&](pipeline::SceneView view,
                                                  std::uint32_t frame_slots,
                                                  std::shared_ptr<preview::PreparedScene> &operation_output,
                                                  diagnostics::Failure &operation_failure,
                                                  std::shared_ptr<const preview::PreparedScene> shared = {}) -> bool {
                    return preview::PreparedScene::open({context,
                                                            prepared.scene,
                                                            prepared.images,
                                                            std::move(view),
                                                            frame_slots,
                                                            staging,
                                                            std::move(shared)},
                        jobs,
                        operation_output,
                        operation_failure,
                        stop);
                };
                const auto execution_started = Clock::now();
                const auto secondary_frame = frame;
                std::shared_ptr<preview::PreparedScene> primary;
                if (!prepare_viewport(std::move(frame), config ? 3 : 1, primary, operation_failure)) {
                    return false;
                }
                if (!primary->source_buffer_observations().empty()) {
                    std::string source_buffer_json;
                    if (!capture_records::write(
                            primary->source_buffer_observations(), source_buffer_json, operation_failure)) {
                        return false;
                    }
                    report.source_buffer_inputs = glz::raw_json{std::move(source_buffer_json)};
                }
                report.view.material_display = pipeline::material_display_name(primary->material_display());
                // 共享几何会保留完整来源。只有实际选择工作台时才报告其地图阶段。
                const bool workbench = prepared.scene->pipeline->kind() == pipeline::Kind::qcodex;
                const bool workbench_forward = workbench && options.technique == render::Technique::forward;
                if (lighting.map_reflection_probes && options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native && !replay &&
                    prepared.scene->map_reflection_lighting) {
                    report.view.map_reflection_probes_prepared =
                        static_cast<std::uint32_t>(prepared.scene->map_reflection_lighting->probes.size());
                }
                if (lighting.map_spot_lighting && options.technique != render::Technique::path_tracing &&
                    primary->material_display() == pipeline::MaterialDisplay::native) {
                    report.view.map_spot_lights_prepared =
                        static_cast<std::uint32_t>(prepared.scene->map_spot_lights.size());
                    if (workbench_forward && prepared.scene->map_area_lighting) {
                        const auto &area = *prepared.scene->map_area_lighting;
                        report.view.map_rectangular_lights_prepared = area.rectangular_light_count;
                        report.view.map_area_spot_lights_prepared =
                            static_cast<std::uint32_t>(area.lights.size()) - area.rectangular_light_count;
                    }
                }
                if (lighting.map_baked_lighting && options.technique == render::Technique::forward &&
                    (primary->material_display() == pipeline::MaterialDisplay::native ||
                        primary->material_display() == pipeline::MaterialDisplay::geometry)) {
                    if (lighting.map_baked_volumes) {
                        for (const auto &volume : prepared.scene->baked_volumes) {
                            report.view.map_baked_sample_rows_prepared +=
                                static_cast<std::uint32_t>(volume->samples.size() - 1);
                        }
                        report.view.map_baked_volume_partitions_prepared =
                            static_cast<std::uint32_t>(prepared.scene->baked_volumes.size());
                    }
                    if (lighting.map_surface_lightmap) {
                        report.view.map_lightmap_atlases_prepared =
                            static_cast<std::uint32_t>(prepared.scene->surface_lightmaps.size());
                        report.view.map_lightmap_receivers_prepared =
                            options.material_display == pipeline::MaterialDisplay::native
                            ? prepared.scene->native_surface_lightmap_receivers
                            : prepared.scene->surface_lightmap_receivers;
                    }
                }
                if (options.map_sky && !options.environment && !options.background &&
                    options.technique != render::Technique::path_tracing) {
                    const auto *region = render::select_sky_region(
                        prepared.scene->sky_regions, prepared.scene->display_model, {eye.x(), eye.y(), eye.z()});
                    const auto *atlas = replay ? prepared.scene->sky_for_atlas(replay->sky_atlas)
                                               : prepared.scene->sky_for_region(region);
                    report.view.map_sky = atlas != nullptr;
                    if (atlas && atlas->distortion) {
                        report.view.map_sky_distortion_reference_phase = 0.0f;
                    }
                    if (replay || !prepared.scene->sky_regions.empty()) {
                        report.view.map_sky_region = map_region;
                        if (report.view.map_sky) {
                            report.view.map_sky_atlas = replay ? *replay->sky_atlas : region ? *region->atlas : 0;
                            if (atlas->mask_blend) {
                                const auto &sampling = atlas->mask_blend->sampling;
                                report.view.map_sky_mask_blend = std::array{sampling[0], sampling[1]};
                            }
                        }
                    }
                }
                report.view.auto_exposure = prepared.scene->pipeline->kind() == pipeline::Kind::ff &&
                    options.auto_exposure && options.view == 0 && (prepared.scene->map_scene || options.environment);
                report.view.map_color_grade = options.map_color_grade && prepared.scene->color_grade &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native;
                report.view.map_veil = options.map_veil && prepared.scene->veil &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native &&
                    std::min(extent.width, extent.height) > 1;
                if (report.view.map_veil) {
                    report.view.map_veil_weight = prepared.scene->veil->weight;
                }
                report.view.map_local_exposure = options.map_local_exposure && prepared.scene->local_exposure &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native && options.view == 0;
                if (report.view.map_local_exposure) {
                    report.view.map_local_exposure_pyramid = prepared.scene->local_exposure->pyramid_guide;
                    report.view.map_local_exposure_weight = prepared.scene->local_exposure->weight;
                    report.view.map_local_exposure_log_luminance_deadzone =
                        prepared.scene->local_exposure->log_luminance_deadzone;
                }
                report.view.map_atmospheric_fog = options.map_atmospheric_fog && active_fog &&
                    options.technique == render::Technique::forward &&
                    (primary->material_display() == pipeline::MaterialDisplay::native ||
                        primary->material_display() == pipeline::MaterialDisplay::geometry);
                if (report.view.map_atmospheric_fog) {
                    report.view.map_atmospheric_fog_state = fog_state;
                }
                report.view.map_water_coverage = options.map_water_coverage && prepared.scene->water_coverage &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::geometry;
                report.view.map_water_transmission = options.map_water_coverage && prepared.scene->water_coverage &&
                    prepared.scene->water_coverage->transmission && options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native;
                if (report.view.map_water_coverage || report.view.map_water_transmission) {
                    report.view.map_water_layer_pages = prepared.scene->water_coverage->layer_pages;
                }
                report.view.map_water_reflection = options.map_water_reflection && report.view.map_water_transmission &&
                    prepared.scene->water_coverage->transmission->constant_surface_response;
                if (report.view.map_water_transmission && options.map_water_direct_lighting && options.view == 0 &&
                    lighting.water_sunlight) {
                    const auto &water = *prepared.scene->water_coverage->transmission;
                    if (water.native_water_sunlight && water.environment_brdf && water.constant_surface_response) {
                        report.view.map_water_direct_lighting = true;
                        report.view.map_water_static_sun_shadow = options.map_water_static_sun_shadow &&
                            !lighting.water_sunlight->radius_radians && water.static_sun_depth.has_value();
                        report.view.map_water_moment_sun_shadow =
                            options.map_water_moment_sun_shadow && report.view.map_water_static_sun_shadow;
                        if (lighting.water_sunlight->radius_radians) {
                            report.view.map_water_direct_model = "solar_disk_unshadowed";
                        } else if (report.view.map_water_moment_sun_shadow) {
                            report.view.map_water_direct_model = "center_half_projected_static_moments";
                            report.view.map_water_moment_sun_edge = options.map_water_moment_sun_edge;
                            report.view.map_water_moment_sun_blend = options.map_water_moment_sun_blend;
                            report.view.map_water_moment_sun_tile_filter = options.map_water_moment_sun_tile_filter;
                            report.view.map_water_moment_sun_history_frames =
                                options.map_water_moment_sun_history_frames;
                        } else if (report.view.map_water_static_sun_shadow) {
                            report.view.map_water_direct_model = "center_half_projected_static_depth";
                        } else {
                            report.view.map_water_direct_model = "center_half_unshadowed";
                        }
                        report.view.map_water_sun_radius_radians = lighting.water_sunlight->radius_radians;
                        report.view.map_water_sun_smoothness_scale = lighting.water_sunlight->smoothness_scale;
                    }
                }
                report.view.map_water_hg_phase = options.map_water_hg_phase && report.view.map_water_transmission &&
                    prepared.scene->water_coverage->transmission->hg_phase.has_value();
                if (report.view.map_water_reflection || report.view.map_water_direct_lighting) {
                    const auto &transmission = *prepared.scene->water_coverage->transmission;
                    const auto &layers = transmission.layers;
                    const bool waves = options.map_water_waves && !transmission.waves.empty();
                    report.view.map_water_environment_brdf = transmission.environment_brdf.has_value();
                    report.view.map_water_thin_film = options.map_water_thin_film && transmission.thin_film.has_value();
                    if (report.view.map_water_thin_film) {
                        report.view.map_water_thin_film_tiles =
                            std::ranges::count_if(prepared.scene->water_coverage->tiles, [](const auto &tile) {
                            return tile.thin_film_depth_type != 0u;
                        });
                    }
                    report.view.map_water_vertex_foam =
                        options.map_water_vertex_foam && waves && transmission.vertex_foam;
                    if (report.view.map_water_vertex_foam) {
                        report.view.map_water_vertex_foam_layers = std::ranges::count_if(layers, [](const auto &layer) {
                            return layer.foam_flags & 1u;
                        });
                    }
                    report.view.map_water_local_foam =
                        options.map_water_local_foam && transmission.local_foam.has_value();
                    if (report.view.map_water_local_foam) {
                        report.view.map_water_local_foam_layers = std::ranges::count_if(layers, [](const auto &layer) {
                            return layer.local_foam != UINT32_MAX;
                        });
                        report.view.map_water_local_foam_detail =
                            options.map_water_local_foam_detail && !transmission.local_foam->details.empty();
                        if (report.view.map_water_local_foam_detail) {
                            const auto &profiles = transmission.local_foam->profiles;
                            report.view.map_water_local_foam_detail_layers =
                                std::ranges::count_if(layers, [&](const auto &layer) {
                                return layer.local_foam != UINT32_MAX &&
                                    profiles[layer.local_foam].detail_layer != UINT32_MAX;
                            });
                        }
                    }
                    if (options.map_water_height_normals && prepared.scene->water_coverage->heights) {
                        report.view.map_water_height_normal_tiles =
                            std::ranges::count_if(prepared.scene->water_coverage->tiles, [waves](const auto &tile) {
                            return tile.height_delta > 0.0f && (!waves || tile.wave_fade_distance[1] == 0.0f);
                        });
                    }
                    report.view.map_water_moving_normals =
                        options.map_water_moving_normals && transmission.moving_normals.has_value();
                    if (report.view.map_water_moving_normals) {
                        report.view.map_water_flow_tiles =
                            std::ranges::count_if(transmission.moving_normals->tiles, [](const auto &tile) {
                            return tile.kind != 0;
                        });
                    }
                    if (report.view.map_water_environment_brdf) {
                        report.view.map_water_smoothness_layers = std::ranges::count_if(layers, [](const auto &layer) {
                            return layer.smoothness >= 0.0f && layer.surface_response[3] >= 0.0f;
                        });
                    }
                    report.view.map_water_base_surface_layers = std::ranges::count_if(layers, [](const auto &layer) {
                        return layer.surface_response[3] >= 0.0f;
                    });
                }
                if (options.map_water_waves && report.view.map_water_transmission) {
                    const auto &water = *prepared.scene->water_coverage;
                    const auto &transmission = *water.transmission;
                    if (!transmission.waves.empty()) {
                        report.view.map_water_wave_components = transmission.waves.size();
                        report.view.map_water_wave_time = options.map_water_wave_time;
                        report.view.map_water_wave_depth_tiles =
                            std::ranges::count_if(water.tiles, [](const auto &tile) {
                            return tile.wave_depth_type == 1u || tile.wave_depth_type >= 3u;
                        });
                        report.view.map_water_wave_depth_atlases = transmission.wave_depths.size();
                        if (!transmission.wave_shore_segments.empty()) {
                            report.view.map_water_wave_shore_tiles =
                                std::ranges::count_if(water.tiles, [](const auto &tile) {
                                return tile.wave_shore_range[1] != 0u;
                            });
                            report.view.map_water_wave_shore_segments = transmission.wave_shore_segments.size();
                        }
                    }
                }
                const auto selected_cloud = prepared.scene->cloud_shape_for_weather(frame.map_weather_row);
                report.view.map_cloud_shape = options.map_cloud_shape && selected_cloud &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::geometry;
                report.view.map_cloud_profile = report.view.map_cloud_shape && selected_cloud->profile &&
                    (!selected_cloud->optics || selected_cloud->optics->rgb_noise_lod_scale > 0);
                report.view.map_cloud_density = options.map_cloud_shape && selected_cloud && selected_cloud->optics &&
                    options.technique == render::Technique::forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native;
                report.view.map_cloud_world_probe = report.view.map_cloud_density &&
                    selected_cloud->optics->world_probe && selected_cloud->optics->world_probe->gain > 0;
                report.view.map_cloud_ambient_occlusion =
                    report.view.map_cloud_world_probe && selected_cloud->optics->ambient_occlusion.has_value();
                report.view.map_cloud_directional_scattering = frame.map_cloud_directional_scattering &&
                    report.view.map_cloud_density && selected_cloud->optics->directional_scattering.has_value() &&
                    map_directional && report.lighting.map_directional_emits.value_or(false);
                if (report.view.map_cloud_density && selected_cloud->optics->rgb_noise_lod_scale == 0.0f) {
                    report.view.map_cloud_density_mode = selected_cloud->optics->linear_noise ? 1u : 0u;
                }
                report.view.map_weather_row = options.map_weather_row;
                if (options.map_surface_weather && workbench_forward &&
                    primary->material_display() == pipeline::MaterialDisplay::native) {
                    report.view.prepared_map_regional_rain =
                        prepared.scene->regional_rain_for_row(frame.map_weather_row, frame.map_weather_phase);
                    const auto volumes = prepared.scene->regional_rain_volumes(
                        frame.map_weather_row, frame.map_weather_phase, frame.map_surface_puddles);
                    if (!volumes.empty()) {
                        report.view.map_regional_rain_pixel_occlusion = frame.map_classified_weather_pixel_occlusion &&
                            prepared.scene->map_weather_depth && prepared.scene->map_weather_noise;
                        report.view.map_regional_puddle_regions =
                            std::ranges::count_if(volumes, [](const render::MapRegionalRainVolume &volume) {
                            return volume.center_edge_puddle[3] > 0.f;
                        });
                    }
                    if (const auto weather =
                            prepared.scene->surface_weather(frame.map_weather_row, frame.map_weather_phase)) {
                        report.view.map_surface_wetness = weather->base_wetness;
                        if (frame.map_surface_puddles && weather->base_puddles) {
                            report.view.map_base_puddles = *weather->base_puddles;
                        }
                    }
                    const auto regions = prepared.scene->weather_regions_for_row(frame.map_weather_row);
                    if (frame.map_surface_puddles && regions && regions->puddle_count != 0) {
                        report.view.map_spatial_puddle_regions = regions->puddle_count;
                    }
                    if (regions && regions->nearest_puddle_count != 0 && !volumes.empty() &&
                        (std::uint32_t(volumes.front().rain[3]) & render::MapRegionalRainVolume::puddle_channel) !=
                            0u) {
                        report.view.map_nearest_puddle_projected_regions =
                            frame.map_nearest_puddle_projection ? regions->nearest_puddle_projected : 0u;
                    }
                    if (regions && regions->nearest_wetness_count != 0 && !volumes.empty() &&
                        (std::uint32_t(volumes.front().rain[3]) &
                            render::MapRegionalRainVolume::base_wetness_channel) != 0u) {
                        report.view.map_nearest_wetness_regions = regions->nearest_wetness_count;
                        report.view.map_nearest_wetness_projected_regions =
                            frame.map_nearest_wetness_projection ? regions->nearest_wetness_projected : 0u;
                    }
                    if (regions && regions->nearest_rain_count != 0 && !volumes.empty() &&
                        (std::uint32_t(volumes.front().rain[3]) & render::MapRegionalRainVolume::rain_channels) != 0u) {
                        report.view.map_nearest_rain_projected_regions =
                            frame.map_nearest_rain_projection ? regions->nearest_rain_projected : 0u;
                    }
                    if (const auto weather = frame.apply_map_classified_weather
                            ? prepared.scene->classified_weather_for_row(frame.map_weather_row)
                            : nullptr) {
                        report.view.map_classified_weather_default_amount = weather->parameters[0][0];
                        if (weather->parameters[0][3] != 0.f) {
                            report.view.map_classified_weather_source_height_amount = weather->parameters[0][3];
                        }
                        if (prepared.scene->map_weather_depth) {
                            report.view.map_classified_weather_pixel_occlusion =
                                frame.map_classified_weather_pixel_occlusion;
                        }
                        if (regions && regions->count != 0) {
                            report.view.map_classified_weather_regions = regions->count;
                            report.view.map_classified_weather_secondary_regions = regions->secondary_count;
                            report.view.map_classified_weather_secondary_projection =
                                regions->secondary_count != 0 && frame.map_classified_weather_secondary_projection;
                        }
                        if (weather->sparse) {
                            report.view.map_classified_weather_sparse_tiles = weather->sparse->count;
                            report.view.map_classified_weather_sparse = frame.map_classified_weather_sparse;
                        }
                    }
                    if (const auto *region = prepared.scene->projected_weather_for_eye({eye.x(), eye.y(), eye.z()})) {
                        report.view.map_projected_weather_region = region->source_row;
                        report.view.map_projected_weather_depth = bool(region->projection);
                    }
                    report.view.map_dynamic_weather_depth_view =
                        prepared.scene->weather_depth_for_eye({eye.x(), eye.y(), eye.z()});
                    report.view.map_weather_time = options.map_weather_time;
                    report.view.map_weather_phase = map_weather_phase;
                }
                if (options.map_static_decals && prepared.scene->decals && workbench_forward &&
                    (primary->material_display() == pipeline::MaterialDisplay::native ||
                        primary->material_display() == pipeline::MaterialDisplay::geometry)) {
                    report.view.map_static_decal_volumes_prepared = prepared.scene->decals->volume_count;
                    if (primary->material_display() == pipeline::MaterialDisplay::native) {
                        report.view.map_static_decal_projected_normals_prepared =
                            prepared.scene->decals->projected_normal_count;
                    }
                }
                for (const auto &issue : primary->material_execution_issues()) {
                    report.diagnostic_materials.push_back({issue.mesh,
                        issue.slot,
                        issue.material_key,
                        issue.algorithm,
                        issue.program,
                        issue.variant,
                        issue.execution_algorithm,
                        issue.native_support,
                        issue.code,
                        issue.message,
                        issue.source ? issue.source->source_id : "",
                        issue.source ? issue.source->asset_id : "",
                        issue.source ? issue.source->source_revision : "",
                        issue.source ? issue.source->source_generation : 0,
                        issue.diagnostic_draw_omitted});
                }
                timings["execution_ns"] = elapsed(execution_started);
                const auto upload_started = Clock::now();
                std::uint64_t uploads = 0;
                while (!primary->execution().ready()) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    HeadlessSubmission upload(context, primary);
                    if (!upload.record_uploads(true, operation_failure)) {
                        return false;
                    }
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    upload.submit_and_wait();
                    ++uploads;
                }
                timings["uploads_ns"] = elapsed(upload_started);
                report.upload_submissions = uploads;
                if (config && config->workload == performance::Workload::transitions) {
                    const performance::TransitionMaterials baseline{
                        prepared.scene, prepared.images, report.material_inputs.str};
                    std::optional<performance::TransitionMaterials> changed;
                    if (!config->material_change_json.empty()) {
                        CaptureSettings change;
                        if (!read_capture_settings(config->material_change_json, change, operation_failure)) {
                            return false;
                        }
                        auto values = options;
                        values.identity = change.identity;
                        values.overrides = change.overrides;
                        const auto conversion = Clock::now();
                        CaptureMaterialReport projection;
                        PreparedGeometry updated;
                        if (!prepare_capture_geometry(
                                *snapshot, backend, values, service, projection, updated, operation_failure, stop)) {
                            return false;
                        }
                        capture_records::Inspection updated_inspection;
                        if (!inspection(updated, updated_inspection, operation_failure)) {
                            return false;
                        }
                        if (!updated_inspection.conversion_ready) {
                            operation_failure = diagnostics::Failure{"material_resolution_failed",
                                qcodex::localization::message(
                                    "message.preview-capture.changed_material_scene_has_unavailable_selected_inputs_or_images")};
                            return false;
                        }
                        std::string projection_json;
                        if (!capture_records::write(projection, projection_json, operation_failure)) {
                            return false;
                        }
                        changed =
                            performance::TransitionMaterials{updated.scene, updated.images, std::move(projection_json)};
                        timings["material_change_conversion_ns"] = elapsed(conversion);
                    }
                    std::string read_4;
                    if (!performance::transitions(primary,
                            context,
                            jobs,
                            baseline,
                            changed,
                            secondary_frame,
                            staging,
                            *config,
                            matrix(vp),
                            matrix(inverse),
                            {eye.x(), eye.y(), eye.z()},
                            lighting,
                            options.flags,
                            read_4,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    report.performance = glz::raw_json{std::move(read_4)};
                } else if (config) {
                    std::shared_ptr<preview::PreparedScene> secondary;
                    std::array<preview::PreparedScene *, 2> viewports{primary.get(), nullptr};
                    std::size_t count = 1;
                    if (config->workload == performance::Workload::shared_device) {
                        const auto preparing = Clock::now();
                        auto shared_frame = secondary_frame;
                        shared_frame.share_scene_resources_only = true;
                        std::shared_ptr<preview::PreparedScene> read_5;
                        if (!prepare_viewport(std::move(shared_frame), 3, read_5, operation_failure, primary)) {
                            return false;
                        }
                        secondary = std::move(read_5);
                        while (!secondary->execution().ready()) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            HeadlessSubmission upload(context, secondary);
                            if (!upload.record_uploads(true, operation_failure)) {
                                return false;
                            }
                            upload.submit_and_wait();
                        }
                        timings["second_viewport_prepare_upload_ns"] = elapsed(preparing);
                        viewports[1] = secondary.get();
                        count = 2;
                    }
                    std::string read_6;
                    if (!performance::measure(std::span(viewports.data(), count),
                            context,
                            *config,
                            *snapshot,
                            animation,
                            *prepared.scene,
                            matrix(vp),
                            matrix(inverse),
                            {eye.x(), eye.y(), eye.z()},
                            lighting,
                            options.flags,
                            read_6,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    report.performance = glz::raw_json{std::move(read_6)};
                }

                const auto workers = jobs.worker_counts();
                const auto compilation_stats = compilation->statistics();
                const auto cpu = static_cast<std::size_t>(jobs::Lane::cpu);
                const auto backend = static_cast<std::size_t>(jobs::Lane::backend);
                report.preparation.cpu_worker_limit = workers.configured[cpu];
                report.preparation.cpu_workers_created = workers.created[cpu];
                report.preparation.backend_worker_limit = workers.concurrency[backend];
                report.preparation.io_workers_created = workers.created[0];
                report.preparation.io_pool_capacity = workers.configured[0];
                report.preparation.compilation = compilation_statistics(compilation_stats);
                report.preparation.before = compilation_statistics(compilation_before);
                report.device_programs = {
                    device_statistics(device_before), device_statistics(device_programs->statistics())};
                report.jobs.before = job_statistics(jobs_before);
                report.jobs.after = job_statistics(jobs.statistics());
                std::uint64_t sampled = 0;
                if (options.technique == render::Technique::path_tracing) {
                    const auto batch_samples = std::gcd(options.path_samples, 4u);
                    while (sampled + batch_samples < options.path_samples) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        HeadlessSubmission sample(context, primary);
                        qcodex::render::PassStatistics statistics;
                        if (!primary->record(sample.commands(),
                                0,
                                render::FrameSnapshot{matrix(vp),
                                    matrix(inverse),
                                    {eye.x(), eye.y(), eye.z()},
                                    {},
                                    {},
                                    render::SurfaceMode::lit,
                                    lighting,
                                    options.flags,
                                    nullptr,
                                    nullptr,
                                    UINT32_MAX,
                                    std::nullopt,
                                    options.path_samples},
                                statistics,
                                operation_failure)) {
                            return false;
                        }
                        sample.submit_and_wait();
                        primary->submitted(0);
                        sampled = statistics.recorded_samples;
                    }
                }
                render::FrameSnapshot capture_snapshot{matrix(vp),
                    matrix(inverse),
                    {eye.x(), eye.y(), eye.z()},
                    {},
                    states,
                    render::SurfaceMode::lit,
                    lighting,
                    options.flags,
                    nullptr,
                    nullptr,
                    UINT32_MAX,
                    std::nullopt,
                    options.path_samples,
                    0,
                    std::nullopt,
                    options.map_weather_time.value_or(0.0),
                    std::nullopt,
                    replay ? std::optional{replay->shader_atlas()} : std::nullopt};
                const auto history_frames =
                    std::max(report.view.map_water_moment_sun_history_frames, options.temporal_frames);
                if (options.temporal_frames) {
                    capture_snapshot.continuity = {0, 0};
                }
                for (std::uint32_t frame = 1; frame < history_frames; ++frame) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    HeadlessSubmission warmup(context, primary);
                    render::PassStatistics recorded;
                    if (!primary->record(warmup.commands(), 0, capture_snapshot, recorded, operation_failure)) {
                        return false;
                    }
                    warmup.submit_and_wait();
                    primary->submitted(0);
                    if (capture_snapshot.continuity) {
                        capture_snapshot.continuity->frame = frame;
                    }
                }
                std::unique_ptr<vulkan::TimestampIntervals> timestamps;
                if (context->info().timestamp_valid_bits) {
                    timestamps = std::make_unique<vulkan::TimestampIntervals>(context, options.raw_outputs ? 3 : 2);
                }
                std::unique_ptr<render::OutputReadback> raw;
                if (options.raw_outputs) {
                    raw_plan = primary->output_capture_plan();
                    if (!raw_plan) {
                        throw std::logic_error("Raw request has no selected execution plan");
                    }
                    std::unique_ptr<qcodex::render::OutputReadback> read_7;
                    if (!primary->begin_output_capture(0, read_7, operation_failure)) {
                        return false;
                    }
                    raw = std::move(read_7);
                }
                HeadlessSubmission batch(context, primary);
                const auto capture_frame = history_frames ? history_frames - 1u : 0u;
                if (!batch.begin_capture(capture_frame, 0, pixels * 2, operation_failure)) {
                    return false;
                }
                const auto recording = Clock::now();
                const auto commands = batch.commands();
                if (timestamps) {
                    timestamps->reset(commands);
                    timestamps->begin(commands, 0);
                }
                qcodex::render::PassStatistics recorded;
                if (!primary->record(commands, 0, capture_snapshot, recorded, operation_failure)) {
                    return false;
                }
                report.recorded_display = recorded.recorded_display;
                report.recorded_commands = {
                    recorded.draw_calls, recorded.triangles, recorded.compute_dispatches, recorded.recorded_samples};
                const auto &recorded_frame = primary->execution().recorded_frame();
                report.view.map_sky_irradiance = recorded_frame.map_environment_gain[2] > 0.f;
                report.view.map_sky_irradiance_blocks = recorded_frame.map_environment_gain[3] > 0.f;
                if (report.view.map_sky_irradiance) {
                    const auto sky = sky_transition.resources ? sky_transition.resources
                                                              : prepared.scene->sky_irradiance_for_state(state_a);
                    report.view.map_sky_irradiance_variant = sky->source_row;
                    if (sky->parameters.baked_volume_blend_radius != 0) {
                        report.view.map_sky_baked_volume_blend_radius = sky->parameters.baked_volume_blend_radius;
                    }
                    report.view.map_sky_irradiance_fallback_texture_row = sky->fallback_source_row;
                    const auto region = primary->observations().map_sky_fallback_region;
                    report.view.map_sky_irradiance_fallback_region = region;
                    if (const auto &boundary = primary->observations().map_sky_projected_boundary) {
                        report.view.map_sky_irradiance_boundary_reprojected = true;
                        report.view.map_sky_irradiance_boundary = boundary;
                    }
                    if (sky_transition.svd_constants_blended) {
                        const auto &transition = *options.map_sky_irradiance_fallback_transition;
                        report.view.map_sky_irradiance_basis_state_b = transition.state;
                        report.view.map_sky_irradiance_basis_weight = transition.weight;
                        report.view.map_sky_irradiance_basis_bias = sky->parameters.basis_bias;
                        if (!report.view.map_sky_irradiance_boundary_reprojected) {
                            report.view.map_sky_irradiance_boundary = sky->parameters.boundary;
                        }
                    }
                    if (sky_transition.fallback_blended && region && sky->uses_state_fallback(*region)) {
                        const auto &transition = *options.map_sky_irradiance_fallback_transition;
                        report.view.map_sky_irradiance_fallback_state_b = transition.state;
                        report.view.map_sky_irradiance_fallback_weight = transition.weight;
                    }
                }
                if ((report.view.map_lightmap_atlases_prepared || report.view.map_sky_irradiance ||
                        report.view.map_baked_sample_rows_prepared || primary->observations().probe_regions) &&
                    lighting.map_surface_lightmap_scale) {
                    report.view.map_surface_lightmap_scale = recorded_frame.map_environment_gain[1];
                }
                if (report.view.map_cloud_density && selected_cloud->optics->directional_scattering) {
                    const auto gain = recorded_frame.map_environment_gain[0];
                    report.view.map_cloud_directional_gain =
                        gain >= 0.f ? gain : selected_cloud->optics->directional_scattering->parameters[0];
                    report.view.map_cloud_directional_scattering &= *report.view.map_cloud_directional_gain > 0.f;
                }
                const auto &weather = recorded_frame.map_weather;
                const float rain_strength = weather[1];
                report.view.map_global_wind = weather[3] > 0.f;
                if (rain_strength > 0.f) {
                    report.view.map_surface_rain_strength = rain_strength;
                }
                if (raw) {
                    raw_plan = primary->output_capture_plan();
                }
                if (timestamps) {
                    timestamps->end(commands, 0);
                    timestamps->begin(commands, 1);
                }
                if (!batch.record_capture(operation_failure)) {
                    return false;
                }

                if (timestamps) {
                    timestamps->end(commands, 1);
                }
                if (raw) {
                    if (timestamps) {
                        timestamps->begin(commands, 2);
                    }
                    if (!raw->record(commands, operation_failure)) {
                        return false;
                    }

                    if (timestamps) {
                        timestamps->end(commands, 2);
                    }
                }
                timings["record_ns"] = elapsed(recording);
                vulkan::SubmissionTiming completion;
                if (raw) {
                    completion.submit_ns = batch.submit();
                    primary->submitted(0);
                    const auto waited = batch.wait(30'000'000'000ull);
                    if (!waited) {
                        operation_failure = diagnostics::Failure{"raw_capture_timeout",
                            qcodex::localization::message(
                                "message.preview-capture.raw_capture_frame_exceeded_its30_second_completion_deadline")};
                        return false;
                    }
                    completion.wait_ns = *waited;
                } else {
                    completion = batch.submit_and_wait();
                    primary->submitted(0);
                }
                timings["queue_submit_ns"] = completion.submit_ns;
                timings["fence_wait_ns"] = completion.wait_ns;
                report.gpu_completed = true;
                timings["gpu_render_ns"] = std::nullopt;
                timings["gpu_copy_ns"] = std::nullopt;
                timings["gpu_raw_copy_ns"] = std::nullopt;
                if (timestamps) {
                    const auto values = timestamps->nanoseconds(0, raw ? 3 : 2);
                    if (values.size() == (raw ? 3u : 2u)) {
                        timings["gpu_render_ns"] = values[0];
                        timings["gpu_copy_ns"] = values[1];
                        if (raw) {
                            timings["gpu_raw_copy_ns"] = values[2];
                        }
                    }
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto reading = Clock::now();
                qcodex::render::RenderedFrame rendered;
                if (!batch.read_capture(rendered, operation_failure, stop)) {
                    return false;
                }
                // 视口切换可替换 primary。报告只读取最终提交的场景。
                const auto denoise = primary->execution().denoise_report(0);
                const auto &observations = primary->observations();
                report.camera_prepass_draws = observations.camera_prepass_draws;
                report.transmission_draws = observations.transmission_draws;
                report.surface_components = observations.surface_components;
                report.terrain_patches = observations.terrain_patches;
                report.terrain_shadow_patches = observations.terrain_shadow_patches;
                report.terrain_page_side = observations.terrain_page_side;
                report.terrain_page_layers = observations.terrain_page_layers;
                report.local_light_selection.boxes = observations.local_light_boxes;
                report.local_light_selection.ids = observations.local_light_ids;
                report.local_light_selection.shadow_ids = observations.local_shadow_ids;
                report.local_light_selection.shadow_instances = observations.local_shadow_instances;
                report.probe_lighting.regions = observations.probe_regions;
                report.probe_lighting.queries = observations.probe_queries;
                report.probe_lighting.irradiance_draws = observations.probe_irradiance_draws;
                report.probe_lighting.sh_draws = observations.probe_sh_draws;
                report.view.map_reflection_probes_selected = observations.map_reflection_selected;
                report.view.map_reflection_irradiance_limited_selected =
                    observations.map_reflection_irradiance_limited_selected;
                if (auto &duration = timings["gpu_render_ns"]; duration) {
                    *duration += denoise.sampling_ns.value_or(0) + denoise.interop_ns.value_or(0);
                }
                report.denoising = {std::string(render::denoiser_name(denoise.requested)),
                    denoise.actual ? std::string(render::denoiser_name(*denoise.actual)) : "",
                    std::string(render::denoise_state_name(denoise.state)),
                    denoise.samples,
                    denoise.enqueue_ns,
                    denoise.filter_ns};
                report.denoising.sampling_ns = denoise.sampling_ns;
                report.denoising.interop_ns = denoise.interop_ns;
                report.denoising.display_ns = denoise.display_ns;
                report.rendered_frame.row_bytes = rendered.row_bytes;
                report.rendered_frame.frame_number = rendered.frame_number;
                report.rendered_frame.time_seconds = rendered.time_seconds;
                rendered_frame = std::move(rendered);
                timings["host_readback_ns"] = elapsed(reading);
                if (raw) {
                    const auto reading_raw = Clock::now();
                    std::vector<qcodex::render::OutputBytes> read_9;
                    if (!raw->read(read_9, operation_failure, stop)) {
                        return false;
                    }
                    raw_bytes = std::move(read_9);
                    timings["raw_readback_ns"] = elapsed(reading_raw);
                }
            }
            if (!reused) {
                device_programs.reset();
                context.reset();
            }
            std::vector<capture_records::Message> messages;
            bool failed = false;
            const auto observed = log->messages();
            for (std::size_t i = first_message; i < observed.size(); ++i) {
                const auto &entry = observed[i];
                failed |= entry.error;
                messages.push_back({entry.error, entry.id, localization::render(entry.message, "en")});
            }
            report.validation = {validation, std::move(messages)};
            if (failed) {
                report.status = "gpu_validation_failed";
                report.timings = std::move(timings);
                std::string text;
                if (!capture_records::write(report, text, operation_failure)) {
                    return false;
                }
                operation_output = CaptureResult{false, std::move(text)};
                return true;
            }
            if (!publisher) {
                operation_failure = diagnostics::Failure{
                    "render_output_unavailable", "Capture requires an injected rendered-frame output factory"};
                return false;
            }
            FramePublication publication;
            if (!publisher(std::move(rendered_frame), [&](diagnostics::Failure &operation_failure) -> bool {
                if (!environment.verify(operation_failure)) {
                    return false;
                }

                return prepared.verify_scene_sources(operation_failure) && verify(operation_failure);
            }, publication, operation_failure, stop)) {
                return false;
            }
            timings["png_encode_ns"] = publication.encode_ns;
            timings["publish_ns"] = publication.publish_ns;
            std::string read_10;
            if (!io::encode_path(output, read_10, operation_failure)) {
                return false;
            }
            report.capture =
                capture_records::Capture{std::move(read_10), publication.bytes, extent.width, extent.height};
            bool success = true;
            if (raw_plan) {
                const auto publishing_raw = Clock::now();
                std::string read_11;
                if (!raw_geometry_provenance(*prepared.scene, read_11, operation_failure, stop)) {
                    return false;
                }
                RawOutputProvenance provenance;
                provenance.identity = {options.raw_outputs->identity.provider_id,
                    options.raw_outputs->identity.family_id,
                    options.raw_outputs->identity.format_version};
                provenance.material_inputs = report.material_inputs;
                provenance.geometry = glz::raw_json{std::move(read_11)};
                std::string device_text;
                if (!capture_records::write(report.device, device_text, operation_failure)) {
                    return false;
                }
                provenance.device = glz::raw_json{std::move(device_text)};
                provenance.capture_settings = report.capture_settings;
                provenance.environment = glz::raw_json{"null"};
                if (report.environment) {
                    std::string environment_text;
                    if (!capture_records::write(*report.environment, environment_text, operation_failure)) {
                        return false;
                    }
                    provenance.environment = glz::raw_json{std::move(environment_text)};
                }
                provenance.frame = {snapshot->session_id, snapshot->read_generation, 0, true, true};
                auto raw_result = save_raw_outputs(output,
                    std::move(raw_bytes),
                    *raw_plan,
                    std::move(provenance),
                    material_sources,
                    stop,
                    [&](diagnostics::Failure &operation_failure) -> bool {
                    if (!environment.verify(operation_failure)) {
                        return false;
                    }

                    return prepared.verify_scene_sources(operation_failure) && verify(operation_failure);
                });
                timings["raw_publish_ns"] = elapsed(publishing_raw);
                success = raw_result.status == "saved";
                std::string raw_text;
                if (!capture_records::write(raw_result, raw_text, operation_failure)) {
                    return false;
                }
                report.raw_outputs = glz::raw_json{std::move(raw_text)};
                if (!success) {
                    report.categories.push_back("raw_output_capture_failed");
                }
            }
            report.status = success ? "captured" : "raw_capture_failed";
            report.timings = std::move(timings);
            std::string text;
            if (!capture_records::write(report, text, operation_failure)) {
                return false;
            }
            operation_output = CaptureResult{success, std::move(text)};
            return true;

        } catch (const vulkan::Error &error) {
            operation_failure = vulkan::failure(error);
            return false;
        }
    } // namespace

    bool capture_preview(const preview::Snapshot &snapshot,
        const std::filesystem::path &output,
        FramePublisher publisher,
        CaptureSettings options,
        const catalog::Service &service,
        const pipeline::Pipeline &backend,
        std::shared_ptr<shader::CompilerCache> compilation,
        jobs::Executor &jobs,
        bool validation,
        CaptureResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::shared_ptr<vulkan::Context> context,
        std::string_view sampling,
        std::shared_ptr<const asset::SourceAnimation> animation,
        std::shared_ptr<render::DeviceCache> device_programs) {
        if (backend.kind() != options.pipeline_kind) {
            operation_failure = invalid("Capture pipeline mismatch");
            return false;
        }
        if (!options.parameters.empty()) {
            operation_failure = invalid("Authored parameters require a material capture source");
            return false;
        }
        if (!preview::verify_source(snapshot.source, operation_failure)) {
            return false;
        }

        const auto started = Clock::now();
        CaptureMaterialReport material_report;
        std::vector<std::shared_ptr<const materials::Instance>> owners;
        PreparedGeometry prepared;
        if (!prepare_capture_geometry(
                snapshot, backend, options, &service, material_report, prepared, operation_failure, stop, &owners)) {
            return false;
        }
        const auto conversion_ns = elapsed(started);
        std::string material_report_json;
        if (!capture_records::write(material_report, material_report_json, operation_failure)) {
            return false;
        }
        auto material_sources = material_report.render_materials.value_or(std::vector<CaptureMaterialSources>{});
        return capture_scene(&snapshot,
            std::move(prepared),
            std::move(material_report_json),
            std::move(material_sources),
            std::move(owners),
            snapshot.display_name,
            options,
            conversion_ns,
            output,
            publisher,
            &service,
            backend,
            std::move(compilation),
            jobs,
            validation,
            operation_output,
            operation_failure,
            stop,
            std::move(context),
            sampling,
            std::move(animation),
            std::move(device_programs),
            [&](diagnostics::Failure &operation_failure) -> bool {
            return preview::verify_source(snapshot.source, operation_failure);
        });
    }

    bool prepare_authored_geometry(const material::InstanceDesc &source,
        int shape,
        const CaptureSettings &options,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!options.scene.objects.empty()) {
            operation_failure = invalid("Scene objects require a geometry source");
            return false;
        }
        qcodex::material::InstanceDesc description;
        if (qcodex::materials::InstanceFailure description_failure;
            !backend.compiler().apply_overrides(source, options.parameters, description, description_failure)) {
            operation_failure = qcodex::materials::instance_failure(description_failure);
            return false;
        }
        qcodex::materials::Instance instance;
        if (qcodex::materials::InstanceFailure instance_failure;
            !backend.compiler().instantiate(description, {}, instance, instance_failure, stop)) {
            operation_failure = qcodex::materials::instance_failure(instance_failure);
            return false;
        }
        auto material = std::make_shared<const materials::Instance>(std::move(instance));
        auto inputs = std::make_shared<materials::PreparedMaterials>();
        if (!materials::prepare_execution_materials(backend.compiler(), *inputs, operation_failure, stop)) {
            return false;
        }
        inputs->materials.push_back({material, {}, true});
        materials::PreparedMeshMaterial use;
        use.material = 0;
        use.instance = material;
        use.inputs_prepared = true;
        use.placements.push_back({});
        inputs->meshes.push_back(std::move(use));
        qcodex::materials::PreparedImageUploads uploads;
        if (!materials::prepare_images(*inputs, "authored-material", uploads, operation_failure, stop)) {
            return false;
        }
        qcodex::pipeline::SceneGeometry geometry;
        if (!backend.primitive(material, shape, geometry, operation_failure, stop)) {
            return false;
        }
        geometry.diagnostic_material = inputs->diagnostic_material;
        geometry.inspection_material = inputs->inspection_material;
        geometry.wire_material = inputs->wire_material;
        geometry.facing_material = inputs->facing_material;
        PreparedGeometry prepared;
        prepared.authored_material = description;
        prepared.materials = std::move(inputs);
        prepared.images = std::make_shared<const materials::PreparedImageUploads>(std::move(uploads));
        prepared.scene = std::make_shared<const pipeline::SceneGeometry>(std::move(geometry));
        std::shared_ptr<const render::GeometrySummary> summary;
        if (!summarize_geometry(*prepared.scene, summary, operation_failure, stop)) {
            return false;
        }
        prepared.geometry = std::move(summary);
        prepared.statistics.vertices = prepared.geometry->vertex_count;
        prepared.statistics.triangles = prepared.geometry->index_count / 3;
        prepared.statistics.instances = 1;
        operation_output = std::move(prepared);
        return true;
    }

    bool capture_material(const material::InstanceDesc &source,
        int shape,
        const std::filesystem::path &output,
        FramePublisher publisher,
        CaptureSettings options,
        const pipeline::Pipeline &backend,
        std::shared_ptr<shader::CompilerCache> compilation,
        jobs::Executor &jobs,
        bool validation,
        CaptureResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (backend.kind() != options.pipeline_kind) {
            operation_failure = invalid("Capture pipeline mismatch");
            return false;
        }
        if (options.raw_outputs || options.only_material || !options.overrides.empty() || options.identity ||
            !source.textures.empty()) {
            operation_failure = invalid(
                "An authored primitive accepts numeric parameters and view settings; native source options require an asset capture");
            return false;
        }
        const auto started = Clock::now();
        PreparedGeometry prepared;
        if (!prepare_authored_geometry(source, shape, options, backend, prepared, operation_failure, stop)) {
            return false;
        }
        const auto &description = *prepared.authored_material;
        const auto &material = prepared.materials->materials.front().instance;
        std::string report;
        if (!capture_records::write(glz::obj{"origin",
                                        "authored_material",
                                        "algorithm",
                                        description.algorithm,
                                        "program",
                                        material->program->description.key.program,
                                        "program_identity",
                                        material->program->identity},
                report,
                operation_failure)) {
            return false;
        }
        return capture_scene(nullptr,
            std::move(prepared),
            std::move(report),
            {},
            {},
            source.label.empty() ? source.algorithm : source.label,
            options,
            elapsed(started),
            output,
            publisher,
            nullptr,
            backend,
            std::move(compilation),
            jobs,
            validation,
            operation_output,
            operation_failure,
            stop,
            {},
            {},
            {},
            {},
            [](diagnostics::Failure &operation_failure) -> bool {
            return true;
        });
    }
} // namespace qcodex::preview
