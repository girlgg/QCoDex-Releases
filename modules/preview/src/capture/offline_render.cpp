#include <qcodex/preview/image_loading.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/preview/offline_render.hpp>
#include <qcodex/preview/headless_submission.hpp>
#include <qcodex/preview/lighting.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/preview/prepared_scene.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/render/environment_input.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include "capture_geometry.hpp"
#include <limits>
#include <numeric>
#include <numbers>
#include <cmath>
#include <chrono>
namespace qcodex::preview {
    namespace {
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point begin) {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - begin).count();
        }
    } // namespace
    bool RenderInput::verify_sources(diagnostics::Failure &operation_failure) const {
        if (!geometry.verify_scene_sources(operation_failure) || !environment.verify(operation_failure)) {
            return false;
        }

        if (snapshot) {
            if (!verify_source(snapshot->source, operation_failure)) {
                return false;
            }
        }
        if (geometry.source && geometry.source->lease) {
            if (!geometry.source->lease->verify(operation_failure)) {
                return false;
            }
        }
        if (geometry.composition_source) {
            if (!geometry.composition_source->verify(operation_failure)) {
                return false;
            }
        }
        for (const auto &[index, lease] : image_leases) {
            if (!lease->verify(operation_failure)) {
                return false;
            }
        }
        if (verify) {
            if (!verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool prepare_render_input(std::shared_ptr<const Snapshot> snapshot,
        const CaptureSettings &options,
        const catalog::Service &catalog,
        const pipeline::Pipeline &backend,
        RenderInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!snapshot) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Rendering requires a frozen preview source"};
            return false;
        }
        if (!validate_capture_settings(options, operation_failure)) {
            return false;
        }
        if (options.raw_outputs || !options.parameters.empty()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                "Offline native rendering requires native material options without raw capture"};
            return false;
        }
        if (!verify_source(snapshot->source, operation_failure)) {
            return false;
        }

        CaptureMaterialReport description;
        PreparedGeometry prepared;
        if (!prepare_capture_geometry(
                *snapshot, backend, options, &catalog, description, prepared, operation_failure, stop)) {
            return false;
        }
        RenderInput result;
        result.mesh_states = scene_object_states(prepared);
        result.geometry = std::move(prepared);
        result.snapshot = std::move(snapshot);
        operation_output = std::move(result);
        return true;
    }
    bool prepare_render_input(const material::InstanceDesc &material,
        int shape,
        const CaptureSettings &options,
        const pipeline::Pipeline &backend,
        RenderInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!validate_capture_settings(options, operation_failure)) {
            return false;
        }
        if (options.raw_outputs || options.only_material || !options.overrides.empty() || options.identity ||
            !material.textures.empty()) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Authored primitive rendering accepts authored parameters and view options"};
            return false;
        }
        PreparedGeometry prepared;
        if (!prepare_authored_geometry(material, shape, options, backend, prepared, operation_failure, stop)) {
            return false;
        }
        RenderInput result;
        result.geometry = std::move(prepared);
        operation_output = std::move(result);
        return true;
    }
    struct OfflineRenderer::Impl {
        ~Impl() {
            // 批次先等待真实 fence，再析构 timestamp、readback、Renderer 与输入。
            pending.reset();
        }
        measurement::Correlation correlation;
        RenderInput input;
        CaptureSettings options;
        std::uint64_t maximum_bytes = 0;
        std::shared_ptr<vulkan::Context> context;
        render::EnvironmentInput environment;
        render::SceneLighting lighting;
        std::optional<pipeline::SceneEnvironmentReplay> map_environment_replay;
        std::shared_ptr<const render::MapSkyIrradiance> map_sky_irradiance_fallback_override;
        std::shared_ptr<render::DeviceCache> programs;
        std::shared_ptr<preview::PreparedScene> renderer;
        render::Matrix vp, inverse;
        render::Point3 eye;
        /// @brief 未固定观察中心时，以参考相机为基准平移跟随线性蒙皮范围，保持镜头距离不变。
        render::Point3 reference_center{}, reference_eye{};
        render::Matrix reference_vp{};
        std::shared_ptr<const render::ScenePose> pose;
        bool capturing = false;
        std::unique_ptr<HeadlessSubmission> pending;
        std::unique_ptr<vulkan::TimestampIntervals> timestamps;
        bool pending_upload = false;
        std::uint32_t pending_samples = 0;
        std::uint32_t sample_budget = 1;
        std::int64_t number = 0;
        double time = 0;
        std::string recorded_display;
        std::uint32_t recorded_samples = 0;
        bool active = false;
        /// @brief 仅在上一帧读回并复核来源后允许下一编号复用 BF 时域历史。
        bool temporal_ready = false;
        render::FrameMeasurements measurements;
        pipeline::SceneView prepared_view;
    };
    OfflineRenderer::OfflineRenderer() : impl(std::make_shared<Impl>()) {}
    OfflineRenderer::~OfflineRenderer() = default;
    bool OfflineRenderer::prepare_input(RenderInput input,
        std::shared_ptr<memory::Budget> budget,
        const CaptureSettings &options,
        std::uint64_t maximum_bytes,
        std::shared_ptr<shader::CompilerCache> compilation,
        bool validation,
        std::unique_ptr<OfflineRenderer> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::Service *catalog) try {
        const measurement::Association association([&] {
            auto value = measurement::correlation();
            if (input.snapshot) {
                value.document = std::to_string(input.snapshot->session_id);
                value.generation = input.snapshot->read_generation;
            }
            return value;
        });
        QCODEX_MEASURE_SCOPE(Preview::PrepareOfflineRenderer);
        if (!validate_capture_settings(options, operation_failure)) {
            return false;
        }
        if (options.temporal_frames) {
            operation_failure = {"invalid_render_input", "Use preview-capture for fixed-camera temporal accumulation"};
            return false;
        }
        if (options.raw_outputs) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Use explicit preview capture for raw GPU resources"};
            return false;
        }
        if (!input.verify_sources(operation_failure)) {
            return false;
        }

        const auto &geometry = input.geometry;
        if (!geometry.scene || !geometry.images || !geometry.geometry || !geometry.geometry->bounds) {
            operation_failure = diagnostics::Failure{
                "geometry_unavailable", "Offline rendering requires prepared geometry with finite bounds"};
            return false;
        }
        const VkExtent2D extent{
            options.width ? options.width : options.edge, options.height ? options.height : options.edge};
        if (std::uint64_t(extent.width) * extent.height * 12 > maximum_bytes) {
            operation_failure = diagnostics::Failure{
                "render_byte_budget", "Frame staging, pixels and encoded output exceed the in-flight byte budget"};
            return false;
        }
        auto result = std::unique_ptr<OfflineRenderer>(new OfflineRenderer);
        auto &self = *result->impl;
        self.options = options;
        self.maximum_bytes = maximum_bytes;
        auto bounds = *geometry.geometry->bounds;
        Vector3 low(bounds[0]), high(bounds[1]);
        if (options.only_material && (!options.center || !options.radius)) {
            std::optional<std::array<Vector3, 2>> selected_bounds;
            if (!isolated_bounds(*geometry.scene, selected_bounds, operation_failure, stop)) {
                return false;
            }
            if (selected_bounds) {
                low = (*selected_bounds)[0];
                high = (*selected_bounds)[1];
            }
        }
        auto center = (low + high) * .5f;
        auto radius = (high - low).length() * .5f;
        const bool local = geometry.map_focus && !options.only_material && !options.center && !options.radius &&
            !options.eye && !options.up;
        if (local) {
            center = Vector3(geometry.map_focus->center);
            radius = geometry.map_focus->radius;
        }
        if (!std::isfinite(radius) || radius <= 0) {
            radius = 1;
        }
        if (options.center) {
            center = Vector3(render::transform_point(geometry.scene->display_model, *options.center));
        }
        if (options.radius) {
            const auto &m = geometry.scene->display_model;
            radius = Vector3{m[0] * *options.radius, m[1] * *options.radius, m[2] * *options.radius}.length();
        }
        render::CameraClipping clipping;
        if (!capture_clipping(
                options, *geometry.scene, *geometry.geometry, center.values, clipping, operation_failure)) {
            return false;
        }
        std::array<float, 3> eye_direction, up;
        if (!capture_camera_directions(options, geometry.scene->source_up_axis, eye_direction, up, operation_failure)) {
            return false;
        }
        if (local) {
            eye_direction = geometry.map_focus->eye_direction;
        }
        self.eye = (center +
            Vector3(eye_direction).normalized() *
                render::camera_frame_distance(float(extent.width) / float(extent.height),
                    radius,
                    clipping.near_plane,
                    options.lens.vertical_fov_degrees))
                       .values;
        if (!capture_clipping(options, *geometry.scene, *geometry.geometry, self.eye, clipping, operation_failure)) {
            return false;
        }
        self.vp = render::multiply(render::preview_projection(float(extent.width) / float(extent.height),
                                       map_clipping(input.snapshot.get(), clipping),
                                       options.lens.vertical_fov_degrees),
            render::look_at(self.eye, center.values, up));
        const auto inverted = render::inverse(self.vp);
        if (!inverted) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "Offline camera matrix is not invertible"};
            return false;
        }
        self.inverse = *inverted;
        self.reference_center = center.values;
        self.reference_eye = self.eye;
        self.reference_vp = self.vp;
        if (input.camera) {
            self.vp = input.camera->view_projection;
            self.inverse = input.camera->inverse;
            self.eye = input.camera->eye;
        }
        if (options.model_lod) {
            input.manual_lod = options.model_lod;
        }
        if (!options.map_installation && input.snapshot && streams_map_geometry(*input.snapshot)) {
            operation_failure = {
                "invalid_capture_settings", "Streaming map capture requires its original installation (--source)"};
            return false;
        }
        if (options.map_installation) {
            if (!catalog || !input.snapshot) {
                operation_failure = {"invalid_render_input", "Map residency requires a catalog and document"};
                return false;
            }
            render::VisibilityView selection;
            MapResidency residency;
            MapCapture capture{options,
                nullptr,
                nullptr,
                input.lighting ? &*input.lighting : nullptr,
                options.map_environment_state ? options.map_environment_state : input.map_environment_state};
            if (!render::visibility_view(
                    self.vp, geometry.scene->display_model, self.eye, selection, operation_failure, input.manual_lod) ||
                !prepare_map_residency(*input.snapshot,
                    *catalog,
                    *options.map_installation,
                    input.geometry,
                    selection,
                    extent.height,
                    options.highest_visible_mips,
                    residency,
                    operation_failure,
                    stop,
                    false,
                    &capture)) {
                return false;
            }
        }
        const auto environment_state =
            options.map_environment_state ? options.map_environment_state : input.map_environment_state;
        if (environment_state) {
            self.map_environment_replay = geometry.scene->environment_replay(*environment_state);
            if (!self.map_environment_replay) {
                operation_failure = {
                    "map_environment_state_unavailable", "Requested original environment state is not bound"};
                return false;
            }
        }
        const auto state_a = environment_state.value_or(0);
        pipeline::SkyIrradianceTransitionReplay sky_transition;
        if (options.map_sky_irradiance_fallback_transition &&
            !geometry.scene->replay_sky_irradiance_transition(
                state_a, *options.map_sky_irradiance_fallback_transition, sky_transition, operation_failure)) {
            return false;
        }
        self.map_sky_irradiance_fallback_override = std::move(sky_transition.resources);
        const auto fog_state = options.map_atmospheric_fog_state.value_or(input.map_atmospheric_fog_state);
        if (fog_state > geometry.scene->atmospheric_fog_states.size()) {
            operation_failure = {
                "map_atmospheric_fog_state_unavailable", "Requested original atmospheric fog state is not bound"};
            return false;
        }
        const auto row = self.map_environment_replay ? self.map_environment_replay->row
                                                     : geometry.scene->map_environment_row(self.eye);
        self.lighting = capture_lighting(*geometry.scene, options, row);
        if (input.lighting && !geometry.scene->owns_lighting()) {
            self.lighting = *input.lighting;
            self.environment = input.environment;
        } else {
            if (!prepare_capture_environment(
                    options, budget, self.lighting, self.environment, operation_failure, stop)) {
                return false;
            }
            if (input.lighting) {
                self.lighting.exposure = input.lighting->exposure;
            }
        }
        orient_lighting(self.lighting, eye_direction);
        self.lighting.map_surface_lightmap_scale = geometry.scene->surface_lightmap_scale(state_a);
        if (!geometry.scene->owns_lighting() && input.environment.environment) {
            self.environment = input.environment;
        }
        vulkan::Options native;
        native.cpu_memory = std::move(budget);
        native.validation = validation;
        if (compilation && !compilation->storage_root().empty()) {
            native.pipeline_cache = compilation->storage_root() / L"driver-pipelines.bin";
        }
        self.context = std::make_shared<vulkan::Context>(native);
        self.programs = std::make_shared<render::DeviceCache>(self.context);
        pipeline::SceneView frame;
        frame.renderer = options.renderer;
        if (options.bf_temporal_motion_divisor) {
            if (!geometry.scene->pipeline || geometry.scene->pipeline->kind() != pipeline::Kind::bf ||
                input.surface_mode != render::SurfaceMode::lit) {
                operation_failure = {"invalid_render_input", "BF temporal rendering requires a lit BF scene"};
                return false;
            }
            frame.bf_temporal_motion_divisor = options.bf_temporal_motion_divisor;
            frame.bf_circular_dof = options.bf_circular_dof;
            frame.bf_motion_shutter = options.bf_motion_shutter;
            frame.continuous_frames = true;
        }
        frame.preparation_priority = jobs::Priority::background;
        frame.technique = options.technique;
        frame.material_display = options.material_display;
        if (frame.material_display == pipeline::MaterialDisplay::native) {
            if (input.surface_mode == render::SurfaceMode::normals) {
                frame.material_display = pipeline::MaterialDisplay::geometry;
            } else if (input.surface_mode == render::SurfaceMode::wire) {
                frame.material_display = pipeline::MaterialDisplay::wire;
            }
        }
        if (options.flags & render::display_facing) {
            frame.material_display = pipeline::MaterialDisplay::face_orientation;
        }
        if (frame.material_display != pipeline::MaterialDisplay::native) {
            self.options.denoise.enabled = false;
        }
        frame.denoise = options.denoise;
        frame.path_batch_samples = std::min(options.path_samples, 4u);
        frame.path_max_depth = options.path_max_depth;
        frame.extent = extent;
        frame.samples = options.technique != render::Technique::forward ? VK_SAMPLE_COUNT_1_BIT : VK_SAMPLE_COUNT_4_BIT;
        frame.capture_output = true;
        frame.compilation = std::move(compilation);
        frame.device_programs = self.programs;
        frame.environment = self.environment.environment;
        frame.map_sky_sample = options.map_sky_sample;
        frame.map_environment_replay = self.map_environment_replay;
        frame.map_sky_irradiance_fallback_override = self.map_sky_irradiance_fallback_override;
        frame.map_sky = options.map_sky;
        frame.map_color_grade = options.map_color_grade;
        frame.map_veil = options.map_veil;
        frame.auto_exposure =
            options.auto_exposure.value_or(geometry.scene->owns_lighting() || self.lighting.asset_meter);
        frame.map_local_exposure = options.map_local_exposure;
        frame.map_atmospheric_fog = options.map_atmospheric_fog;
        frame.map_atmospheric_fog_state = fog_state;
        frame.map_water_coverage = options.map_water_coverage;
        frame.map_water_reflection = options.map_water_reflection;
        frame.effect_distortion_vectors = options.effect_distortion_vectors;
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
            ? input.geometry.scene->weather_phase_for_time(frame.map_weather_row, *options.map_weather_time)
            : std::nullopt;
        frame.map_weather_phase = options.map_weather_phase.value_or(timed_weather_phase.value_or(0.f));
        frame.values.light_count[1] = 1;
        frame.values.view_projection = self.vp;
        frame.values.inverse_view_projection = self.inverse;
        frame.values.camera_exposure = {self.eye[0], self.eye[1], self.eye[2], self.lighting.exposure};
        frame.lights.assign(self.lighting.lights.begin(), self.lighting.lights.begin() + self.lighting.count);
        self.prepared_view = std::move(frame);
        self.correlation = measurement::correlation();
        if (input.snapshot) {
            self.correlation.document = std::to_string(input.snapshot->session_id);
            self.correlation.generation = input.snapshot->read_generation;
        }
        self.input = std::move(input);
        operation_output = std::move(result);
        return true;

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    bool OfflineRenderer::open(RenderInput input,
        const CaptureSettings &options,
        std::uint64_t maximum_bytes,
        std::shared_ptr<shader::CompilerCache> compilation,
        jobs::Executor &executor,
        bool validation,
        std::unique_ptr<OfflineRenderer> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::unique_ptr<OfflineRenderer> result;
        if (!prepare_input(std::move(input),
                executor.memory_budget(),
                options,
                maximum_bytes,
                std::move(compilation),
                validation,
                result,
                failure,
                stop)) {
            return false;
        }
        auto &self = *result->impl;
        if (!preview::PreparedScene::open({self.context,
                                              self.input.geometry.scene,
                                              self.input.geometry.images,
                                              std::move(self.prepared_view),
                                              1,
                                              std::make_shared<render::StagingBudget>(executor.memory_budget())},
                executor,
                self.renderer,
                failure,
                stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    jobs::Work<std::unique_ptr<OfflineRenderer>> OfflineRenderer::prepare_async(RenderInput input,
        CaptureSettings options,
        std::uint64_t maximum_bytes,
        std::shared_ptr<shader::CompilerCache> compilation,
        jobs::Executor &executor,
        bool validation,
        const catalog::Service &catalog,
        std::stop_token stop) {
        std::unique_ptr<OfflineRenderer> result;
        diagnostics::Failure failure;
        if (!prepare_input(std::move(input),
                executor.memory_budget(),
                options,
                maximum_bytes,
                std::move(compilation),
                validation,
                result,
                failure,
                stop,
                &catalog)) {
            co_return failure;
        }
        auto &self = *result->impl;
        auto scene = co_await preview::PreparedScene::prepare_async(
            {self.context,
                self.input.geometry.scene,
                self.input.geometry.images,
                std::move(self.prepared_view),
                1,
                std::make_shared<render::StagingBudget>(executor.memory_budget())},
            executor,
            stop);
        if (!scene) {
            co_return scene.error();
        }
        self.renderer = std::move(scene).value();
        co_return std::move(result);
    }
    bool OfflineRenderer::begin_frame(
        std::int64_t number, double time, diagnostics::Failure &operation_failure, std::stop_token stop) {
        auto &self = *impl;
        if (self.active || self.pending || !std::isfinite(time)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Offline frame cannot start while another frame is active"};
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!verify(operation_failure)) {
            return false;
        }

        self.pose.reset();
        self.measurements = {};
        const auto evaluating = Clock::now();
        if (self.input.evaluate) {
            std::shared_ptr<const render::ScenePose> pose;
            if (!self.input.evaluate(time, pose, operation_failure)) {
                return false;
            }
            const auto &scene = *self.input.geometry.scene;
            if (pose && !self.input.camera && !self.options.center && !scene.joint_bounds.empty()) {
                const auto fit = scene.pose_fit(pose->joints);
                if (!fit) {
                    operation_failure = {"invalid_render_input", "Animation has no finite posed extent"};
                    return false;
                }
                const auto target = render::transform_point(scene.display_model, fit->center);
                auto shift = render::identity_matrix;
                for (size_t axis = 0; axis < 3; ++axis) {
                    const auto delta = target[axis] - self.reference_center[axis];
                    self.eye[axis] = self.reference_eye[axis] + delta;
                    shift[12 + axis] = -delta;
                }
                self.vp = render::multiply(self.reference_vp, shift);
                const auto inverse = render::inverse(self.vp);
                if (!inverse) {
                    operation_failure = {"invalid_render_input", "Animation camera matrix is not invertible"};
                    return false;
                }
                self.inverse = *inverse;
            }
            self.pose = std::move(pose);
        }
        self.measurements.pose_ns = elapsed(evaluating);
        if (!self.temporal_ready || self.number == std::numeric_limits<std::int64_t>::max() ||
            number != self.number + 1 || time < self.time) {
            self.renderer->reset_history(static_cast<std::uint32_t>(number) ^
                static_cast<std::uint32_t>(static_cast<std::uint64_t>(number) >> 32));
        }
        self.temporal_ready = false;
        self.number = number;
        self.time = time;
        self.recorded_display.clear();
        self.recorded_samples = 0;
        self.active = true;
        return true;
    }
    bool OfflineRenderer::step(std::optional<render::RenderedFrame> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) try {
        auto &self = *impl;
        if (!self.active) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "No offline frame is active"};
            return false;
        }
        const measurement::Association association([&] {
            auto value = self.correlation;
            value.frame = static_cast<std::uint64_t>(self.number);
            return value;
        });
        QCODEX_MEASURE_SCOPE(Preview::OfflineFrameStep);
        if (self.pending) {
            // Retirement precedes cancellation and release of dependent resources.
            if (!self.pending->poll()) {
                operation_output = std::optional<render::RenderedFrame>{};
                return true;
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            self.recorded_samples = self.pending_samples;
            render::DenoiseReport denoising;
            if (!self.pending_upload && !self.renderer->execution().finish_denoising(0, denoising, operation_failure)) {
                return false;
            }
            if (self.timestamps) {
                const auto values = self.timestamps->nanoseconds(0, self.capturing ? 2 : 1);
                const auto add = [](std::optional<std::uint64_t> &target, std::uint64_t value) {
                    target = target.value_or(0) + value;
                };
                if (!values.empty()) {
                    const auto execution_ns =
                        values[0] + denoising.sampling_ns.value_or(0) + denoising.interop_ns.value_or(0);
                    add(self.pending_upload ? self.measurements.gpu_upload_ns : self.measurements.gpu_render_ns,
                        execution_ns);
                    if (!self.pending_upload && target_samples()) {
                        if (execution_ns > 12'000'000) {
                            self.sample_budget = std::max(1u, self.sample_budget / 2);
                        } else if (execution_ns < 4'000'000) {
                            self.sample_budget = std::min(4u, self.sample_budget + 1);
                        }
                    }
                }
                if (values.size() == 2) {
                    add(self.measurements.gpu_readback_ns, values[1]);
                }
                self.timestamps.reset();
            }

            if (self.capturing) {
                const auto reading = Clock::now();
                qcodex::render::RenderedFrame frame;
                if (!self.pending->read_capture(frame, operation_failure, stop)) {
                    return false;
                }
                self.measurements.readback_ns += elapsed(reading);
                frame.measurements = self.measurements;
                self.capturing = false;
                self.pending.reset();
                self.active = false;
                if (!verify(operation_failure)) {
                    return false;
                }

                self.temporal_ready = self.options.bf_temporal_motion_divisor > 0;
                operation_output = std::optional<render::RenderedFrame>(std::move(frame));
                return true;
            }
            self.pending.reset();
            operation_output = std::optional<render::RenderedFrame>{};
            return true;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!verify(operation_failure)) {
            return false;
        }

        auto batch = std::make_unique<HeadlessSubmission>(self.context, self.renderer);
        const auto commands = batch->commands();
        const bool uploading = !self.renderer->execution().ready();
        if (!uploading) {
            self.input.geometry.map_commitment.reset();
        }
        std::unique_ptr<vulkan::TimestampIntervals> timestamps;
        if (self.context->info().timestamp_valid_bits) {
            timestamps = std::make_unique<vulkan::TimestampIntervals>(self.context, 2);
            timestamps->reset(commands);
            timestamps->begin(commands, 0);
        }
        const auto recording = Clock::now();
        if (uploading) {
            if (!batch->record_uploads(false, operation_failure)) {
                return false;
            }

        } else {
            const auto sample_budget =
                target_samples() ? std::min(self.sample_budget, self.options.path_samples - self.recorded_samples) : 1u;
            const bool final = !target_samples() || self.recorded_samples + sample_budget >= self.options.path_samples;
            if (final) {
                if (!batch->begin_capture(self.number, self.time, self.maximum_bytes, operation_failure)) {
                    return false;
                }
                self.capturing = true;
            }
            qcodex::render::PassStatistics statistics;
            if (!self.renderer->record(batch->commands(),
                    0,
                    render::FrameSnapshot{.view_projection = self.vp,
                        .inverse = self.inverse,
                        .eye = self.eye,
                        .manual_lod = self.input.manual_lod,
                        .states = self.input.mesh_states,
                        .mode = self.input.surface_mode,
                        .lighting = self.lighting,
                        .display_flags = self.options.flags,
                        .pose = self.pose.get(),
                        .maximum_path_samples = sample_budget,
                        .path_sample_target = self.options.path_samples,
                        .map_time_seconds = self.options.map_weather_time.value_or(self.time),
                        .map_sky_atlas_override = self.map_environment_replay
                            ? std::optional{self.map_environment_replay->shader_atlas()}
                            : std::nullopt,
                        .material_time_seconds = self.time,
                        .effect_time_seconds = self.time,
                        .effect_stop_seconds = self.options.effect_stop_seconds,
                        .effect_component = self.options.effect_component,
                        .effect_detail = self.options.effect_detail,
                        .effect_quality = self.options.effect_quality,
                        .map_effects = self.options.map_effects},
                    statistics,
                    operation_failure)) {
                return false;
            }
            self.recorded_display = std::move(statistics.recorded_display);
            self.pending_samples = static_cast<std::uint32_t>(statistics.recorded_samples);
            if (self.capturing) {
                if (timestamps) {
                    timestamps->end(commands, 0);
                    timestamps->begin(commands, 1);
                }
                if (!batch->record_capture(operation_failure)) {
                    return false;
                }
            }
        }
        if (timestamps) {
            timestamps->end(commands, self.capturing ? 1 : 0);
        }
        self.measurements.record_ns += elapsed(recording);
        self.measurements.submit_ns += batch->submit();
        if (!uploading) {
            self.renderer->submitted(0);
        }
        self.pending_upload = uploading;
        self.timestamps = std::move(timestamps);
        self.pending = std::move(batch);
        operation_output = std::optional<render::RenderedFrame>{};
        return true;

    } catch (const vulkan::Error &error) {
        operation_failure = vulkan::failure(error);
        return false;
    }
    void OfflineRenderer::save_pipeline_cache() const {
        if (!impl->context) {
            return;
        }
        diagnostics::Failure cache_failure;
        if (!impl->context->save_pipeline_cache(cache_failure)) {
            impl->context->validation_log()->append(
                {false, "QCoDex-PipelineCacheSave", "Driver pipeline cache could not be saved"});
        }
    }
    bool OfflineRenderer::verify(diagnostics::Failure &operation_failure) const {
        if (!impl->environment.verify(operation_failure)) {
            return false;
        }

        return impl->input.verify_sources(operation_failure);
    }
    jobs::Task<void> OfflineRenderer::await_submission(vulkan::SubmissionObserver &observer) {
        jobs::Promise<void> completion;
        auto task = completion.task();
        if (!impl->pending || impl->pending->submission().completed()) {
            completion.resolve({});
            return task;
        }
        completion.waiting(jobs::WaitReason::dependency);
        observer.observe(impl->pending->submission(),
            impl,
            [state = impl, completion](std::uint64_t wait_ns, std::optional<diagnostics::Failure> failure) {
            state->measurements.wait_ns += wait_ns;
            if (failure) {
                completion.resolve(*failure);
            } else {
                completion.resolve({});
            }
        });
        return task;
    }
    std::string_view OfflineRenderer::recorded_display() const {
        return impl->recorded_display;
    }
    std::uint32_t OfflineRenderer::samples() const {
        return impl->recorded_samples;
    }
    std::uint32_t OfflineRenderer::target_samples() const {
        return impl->options.technique == render::Technique::path_tracing ? impl->options.path_samples : 0;
    }
} // namespace qcodex::preview
