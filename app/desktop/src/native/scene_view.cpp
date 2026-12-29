#include "scene_view.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/memory/budget.hpp>
#include "theme.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <utility>
#include "widgets.hpp"
#include <SDL3/SDL.h>
#include <format>
#include <numbers>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/preview/lighting.hpp>
#include <qcodex/preview/image_loading.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/vulkan/resources.hpp>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace qcodex::desktop {
    struct SceneView::Execution {
        explicit Execution(std::shared_ptr<preview::PreparedScene> scene) : scene(std::move(scene)) {
            composite_texture.SetStatus(ImTextureStatus_OK);
        }
        ~Execution() {
            for (const auto &slot : slots) {
                if (slot.texture) {
                    ImGui_ImplVulkan_RemoveTexture(slot.texture);
                }
            }
        }

        struct Slot {
            VkDescriptorSet texture = VK_NULL_HANDLE;
            /// @brief 图像生成和窗口合成的提交记录，可来自同一批命令。
            std::shared_ptr<const WindowPresentation::FrameCompletion> rendering, composition;
            Frame frame;
        };
        std::shared_ptr<preview::PreparedScene> scene;
        std::shared_ptr<const preview::RenderInput> retired_input;
        std::array<Slot, 2> slots;
        /// @brief 仅实际录制场景时推进。录制或提交失败留下断点，使下一帧拒绝过期历史。
        std::uint32_t recording_index = 0;
        /// @brief ImGui 录制时读取描述符，场景录制成功后才切换到新图像。
        ImTextureData composite_texture;
        std::shared_ptr<const WindowPresentation::FrameCompletion> upload;
        diagnostics::Failure failure;
    };

    SceneView::SceneView(Services services, std::string language)
        : services(std::move(services)), language(std::move(language)), preparation(this->services.jobs),
          frame_releases(this->services.jobs, jobs::Lane::io), environment_jobs(this->services.jobs, jobs::Lane::io) {}

    SceneView::~SceneView() {
        stop_navigation();
    }

    void SceneView::request_shutdown() {
        stop_navigation();
        preparation.cancel();
        environment_jobs.request_shutdown();
        if (candidate) {
            candidate->scene->execution().cancel_upload_preparation();
        }
        if (displayed_frame.owner == shown) {
            displayed_frame = {};
        }
    }

    bool SceneView::frames_idle() const {
        // 窗口命令在提交 fence 退休前持有执行器，只有视口独占时才允许拆出场景。
        return frame_releases.idle() && std::ranges::all_of(retiring_frames, [](const auto &frame) {
            return frame.use_count() == 1;
        });
    }

    bool SceneView::drained() const {
        return frames_idle() && preparation.idle() && environment_jobs.idle() && shown.use_count() <= 1 &&
            candidate.use_count() <= 1 && displayed_frame.owner.use_count() <= 1;
    }

    void SceneView::retire_candidate() {
        if (candidate && pending_input && pending_input->snapshot &&
            preview::streams_map_geometry(*pending_input->snapshot)) {
            candidate->scene->execution().cancel_upload_preparation();
            candidate->retired_input = pending_input;
            retiring_frames.push_back(std::move(candidate));
        }
        candidate.reset();
    }

    bool SceneView::collect_map_frames() {
        if (frame_releases.idle() && !retiring_frames.empty()) {
            release_frames(frame_releases, {}, false);
        }
        return retiring_frames.empty() && frame_releases.idle() &&
            (!displayed_frame.owner || !displayed_frame.owner->retired_input);
    }

    void SceneView::release_retired(jobs::TaskScope &releases, std::shared_ptr<const preview::Snapshot> snapshot) {
        for (auto *execution : {&shown, &candidate, &displayed_frame.owner}) {
            if (*execution) {
                retiring_frames.push_back(std::move(*execution));
            }
        }
        if (snapshot || document || pending_input || !retiring_frames.empty()) {
            release_frames(releases, std::move(snapshot), true);
        }
    }

    void SceneView::release_frames(
        jobs::TaskScope &releases, std::shared_ptr<const preview::Snapshot> snapshot, bool closing) {
        std::vector<std::shared_ptr<preview::PreparedScene>> scenes;
        std::vector<std::shared_ptr<const preview::RenderInput>> inputs;
        // 窗口提交在 fence 完成前持有帧。未退休的帧不阻塞其他独占帧退出。
        std::erase_if(retiring_frames, [&](auto &frame) {
            if (!closing && frame.use_count() != 1) {
                return false;
            }
            scenes.push_back(std::move(frame->scene));
            inputs.push_back(std::move(frame->retired_input));
            return true;
        });
        if (!closing && scenes.empty()) {
            return;
        }
        QCODEX_MEASURE_COUNT(Desktop::RetiredScenes, scenes.size());
        if (closing) {
            inputs.push_back(std::move(pending_input));
            inputs.push_back(std::move(document));
        }
        // 只在关闭地图时通知已有回收器清理空闲条目。换档保留同一来源的热索引。
        const auto budget =
            snapshot && preview::streams_map_geometry(*snapshot) ? services.jobs.memory_budget() : nullptr;
        releases.launch("desktop.release-scene",
            [scenes = std::move(scenes), inputs = std::move(inputs), snapshot = std::move(snapshot), budget](
                jobs::TaskContext &) mutable -> tasks::Result<void> {
            QCODEX_MEASURE_SCOPE(Desktop::ReleaseSceneInputs);
            scenes.clear();
            inputs.clear();
            snapshot.reset();
            if (budget) {
                budget->reclaim();
            }
            return {};
        });
    }

    void SceneView::set_document(std::shared_ptr<const preview::RenderInput> document) {
        if (this->document == document) {
            return;
        }
        bool same_document = false;
        if (this->document && this->document->snapshot && document && document->snapshot) {
            const auto &previous = this->document->snapshot->request.origin;
            const auto &next = document->snapshot->request.origin;
            if (const auto *previous_asset = std::get_if<preview::AssetOrigin>(&previous)) {
                const auto *next_asset = std::get_if<preview::AssetOrigin>(&next);
                same_document = next_asset && *previous_asset == *next_asset;
            } else if (const auto *previous_project = std::get_if<preview::EditorOrigin>(&previous)) {
                const auto *next_project = std::get_if<preview::EditorOrigin>(&next);
                same_document = next_project && previous_project->project_id == next_project->project_id &&
                    previous_project->registration == next_project->registration;
            }
        }
        if (same_document) {
            remember_displayable_frame();
        } else {
            displayed_frame = {};
        }
        preparation.cancel();
        progress.reset();
        stop_navigation();
        ++view_revision;
        retire_candidate();
        pending_input.reset();
        candidate_failure = {};
        this->document = std::move(document);
        pose.reset();
        mesh_states.reset();
        shown.reset();
        validating = false;
        first_frame_ready = false;
        overview_released = false;
        requested = {};
        failure = {};
        center = {};
        radius = 1.0F;
        if (!same_document) {
            renderer = "auto";
            exposure_compensation = 0;
            bf_temporal_motion_divisor = 0;
            bf_motion_shutter = 0;
            focus_edit = {};
            applied_focus.reset();
            playback_origin = ImGui::GetTime();
            playback_offset = 0;
            playback_speed = 1;
            frozen_effect_time.reset();
            stop_emission.reset();
            solo_component.reset();
            ++playback_generation;
            highlighted_bone.reset();
            picked_bone.reset();
            collision_only = picked_collision = false;
            collision_selection = 0;
            display_flags &= ~render::display_collision;
            offset = {};
            camera_axis = -1;
            distance_scale = 1.0F;
        }
        if (!this->document || !this->document->geometry.geometry || !this->document->geometry.scene) {
            return;
        }
        if (surface_mode == render::SurfaceMode::wire && !wire_available()) {
            surface_mode = render::SurfaceMode::lit;
        }
        const auto &geometry = *this->document->geometry.geometry;
        if (geometry.bounds) {
            const auto &[low, high] = *geometry.bounds;
            for (std::size_t axis = 0; axis < center.size(); ++axis) {
                center[axis] = (low[axis] + high[axis]) * 0.5F;
            }
            radius = std::max(0.001F, 0.5F * std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]));
        }
        if (!same_document) {
            frame_view();
        }
        const auto &scene = *this->document->geometry.scene;
        if (scene.pipeline->resolve_renderer(scene, renderer).empty()) {
            renderer = "auto";
        }
        if (scene.owns_lighting()) {
            lighting = {};
            environment_task.cancel();
            environment_task = {};
            requested_studio = -1;
            environment = {};
            return;
        }
        preview::prepare_lighting(lighting_options.rigs[lighting_options.preset],
            this->document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y,
            lighting,
            failure);
        request_environment();
    }

    void SceneView::stage_input(std::shared_ptr<const preview::RenderInput> next) {
        if (pending_input == next ||
            (next &&
                (!document || next->snapshot != document->snapshot ||
                    (next->geometry.scene != document->geometry.scene &&
                        (!next->snapshot || !preview::streams_map_geometry(*next->snapshot) || !next->geometry.scene ||
                            !document->geometry.scene ||
                            next->geometry.scene->display_model != document->geometry.scene->display_model))))) {
            return;
        }
        preparation.cancel();
        progress.reset();
        retire_candidate();
        validating = false;
        candidate_failure = {};
        overview_released = false;
        pending_input = std::move(next);
        requested = {};
    }

    void SceneView::set_pose(std::shared_ptr<const render::ScenePose> value) {
        if (pose != value) {
            ++view_revision;
        }
        pose = std::move(value);
    }

    void SceneView::set_mesh_states(std::vector<render::MeshViewState> states) {
        if (mesh_states ? *mesh_states == states : states.empty()) {
            return;
        }
        if (states.empty()) {
            mesh_states.reset();
        } else {
            mesh_states = std::make_shared<const std::vector<render::MeshViewState>>(std::move(states));
        }
        ++view_revision;
    }

    bool SceneView::set_camera(std::optional<float> yaw,
        std::optional<float> pitch,
        std::optional<float> zoom,
        std::optional<float> vertical_fov,
        std::optional<preview::PreparedGeometry::MapFocus> focus,
        std::optional<float> effect_time) {
        if (effect_time &&
            (!std::isfinite(*effect_time) || (*effect_time < 0 && *effect_time != -1) || *effect_time > 1e9F)) {
            return false;
        }
        if ((vertical_fov && (!std::isfinite(*vertical_fov) || *vertical_fov < 1 || *vertical_fov > 170)) ||
            (yaw && !std::isfinite(*yaw)) || (pitch && (!std::isfinite(*pitch) || std::abs(*pitch) > 1.5F)) ||
            (zoom && (!std::isfinite(*zoom) || *zoom < 0.1F || *zoom > 15.0F))) {
            return false;
        }
        if (focus) {
            if (!document || !document->geometry.scene) {
                return false;
            }
            const auto &model = document->geometry.scene->display_model;
            const auto point = render::transform_point(model, focus->center);
            const float size = focus->radius * std::hypot(model[0], model[1], model[2]);
            if (!std::isfinite(size) || size <= 0 || !std::ranges::all_of(point, [](float v) {
                return std::isfinite(v);
            })) {
                return false;
            }
            focus_radius = size;
            for (std::size_t axis = 0; axis < center.size(); ++axis) {
                offset[axis] = point[axis] - center[axis];
            }
            ++view_revision;
        }
        if (effect_time) {
            if (*effect_time < 0 && frozen_effect_time) {
                playback_offset = *frozen_effect_time;
                playback_origin = ImGui::GetTime();
            }
            frozen_effect_time = *effect_time < 0 ? std::optional<double>{} : std::optional<double>{*effect_time};
            ++view_revision;
        }
        if ((vertical_fov && *vertical_fov != fov) || (yaw && angle != *yaw) || (pitch && elevation != *pitch) ||
            (zoom && distance_scale != *zoom)) {
            if (yaw || pitch) {
                camera_axis = -1;
            }
            fov = vertical_fov.value_or(fov);
            angle = yaw.value_or(angle);
            elevation = pitch.value_or(elevation);
            distance_scale = zoom.value_or(distance_scale);
            ++view_revision;
        }
        return true;
    }

    bool SceneView::release_overview() {
        if (!shown || candidate || pending_input || preparation.pending() || !document || !document->snapshot ||
            !preview::streams_map_geometry(*document->snapshot) || !first_frame_ready ||
            (displayed_frame.owner && displayed_frame.owner != shown)) {
            return false;
        }
        const auto *base =
            std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&document->snapshot->source);
        if (!base || !*base || document->geometry.preview_source != *base) {
            return false;
        }
        displayed_frame = {};
        retiring_frames.push_back(std::move(shown));
        overview_released = true;
        return true;
    }

    void SceneView::restore_overview() {
        if (overview_released) {
            overview_released = false;
            requested = {};
        }
    }

    bool SceneView::visibility_camera(render::VisibilityView &out, std::uint32_t &height) const {
        if (!document || (!shown && !overview_released) || !requested.width || !requested.height) {
            return false;
        }
        const auto frame = camera(requested);
        height = requested.height;
        diagnostics::Failure failure;
        return render::visibility_view(
            frame.view_projection, document->geometry.scene->display_model, frame.eye, out, failure, frame.manual_lod);
    }

    SceneView::Frame SceneView::frame_state() const {
        Frame state;
        state.generation = document && document->snapshot ? document->snapshot->read_generation : 0;
        state.revision = view_revision;
        if (shown && document &&
            current_renderer() !=
                document->geometry.scene->pipeline->resolve_renderer(*document->geometry.scene, renderer)) {
            return state;
        }
        state.uploaded = static_cast<bool>(shown);
        if (shown) {
            for (const auto &slot : shown->slots) {
                const bool composed = slot.composition && slot.composition->retired();
                if ((slot.frame.complete || composed) && slot.frame.revision == view_revision &&
                    slot.frame.number > state.number) {
                    state = slot.frame;
                    state.complete = true;
                    state.presented = composed && slot.composition->presented();
                }
            }
        }
        if (shown) {
            const auto uploads = shown->scene->execution().upload_statistics();
            state.upload_bytes = uploads.bytes;
            state.device_reuses = uploads.device_reuses;
        }
        return state;
    }

    const diagnostics::Failure &SceneView::error() const {
        return shown && !shown->failure.code.empty() ? shown->failure : failure;
    }

    SceneView::LoadStage SceneView::load_stage() const {
        if (!document || !document->geometry.scene) {
            return LoadStage::idle;
        }
        if (first_frame_ready) {
            return LoadStage::ready;
        }
        if (shown) {
            const bool complete = std::ranges::any_of(shown->slots, [](const auto &slot) {
                return slot.frame.number && slot.rendering && slot.rendering->retired();
            });
            return complete ? LoadStage::ready : LoadStage::first_frame;
        }
        if (validating) {
            return LoadStage::verifying;
        }
        if (candidate) {
            return LoadStage::uploading;
        }
        return progress && progress->total.load() ? LoadStage::passes : LoadStage::preparing;
    }

    std::pair<std::uint64_t, std::uint64_t> SceneView::load_counts(LoadStage stage) const {
        if (stage == LoadStage::passes && progress) {
            return {progress->completed.load(), progress->total.load()};
        }
        if (stage == LoadStage::uploading && candidate) {
            const auto stats = candidate->scene->execution().upload_statistics();
            return {stats.bytes, stats.planned_bytes};
        }
        return {};
    }

    std::string_view SceneView::load_stage_label(LoadStage stage) {
        switch (stage) {
        case LoadStage::preparing:
            return "ui.PreviewTab.loading_scene";
        case LoadStage::passes:
            return "ui.PreviewTab.loading_passes";
        case LoadStage::uploading:
            return "ui.PreviewTab.loading_upload";
        case LoadStage::verifying:
            return "ui.PreviewTab.loading_verify";
        case LoadStage::first_frame:
            return "ui.PreviewTab.loading_first_frame";
        default:
            return {};
        }
    }

    std::string_view SceneView::current_renderer() const {
        return shown ? shown->scene->renderer_id() : std::string_view{};
    }

    bool SceneView::set_renderer(std::string_view id) {
        if (!document || !document->geometry.scene || id.empty()) {
            return false;
        }
        const auto &scene = *document->geometry.scene;
        const auto selected = scene.pipeline->resolve_renderer(scene, id);
        if (selected.empty()) {
            return false;
        }
        const bool changed = selected != scene.pipeline->resolve_renderer(scene, renderer);
        renderer = id;
        if (changed || !failure.code.empty()) {
            reset_plan();
        }
        return true;
    }

    void SceneView::set_lighting(const preview::LightingOptions &options) {
        if (!preview::validate_lighting(options, environment_failure)) {
            return;
        }
        lighting_options = options;
        if (document && document->geometry.scene && document->geometry.scene->owns_lighting()) {
            return;
        }
        if (document && document->geometry.scene) {
            const bool previous_meter = lighting.asset_meter;
            preview::prepare_lighting(options.rigs[options.preset],
                document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y,
                lighting,
                failure);
            if (request_environment() || previous_meter != lighting.asset_meter) {
                reset_plan();
            } else {
                ++view_revision;
            }
        }
    }

    float SceneView::motion_shutter() const {
        return temporal_motion_divisor() > 0 ? bf_motion_shutter : 0;
    }

    std::optional<std::array<float, 5>> SceneView::circular_dof() const {
        return temporal_motion_divisor() > 0 ? applied_focus : std::nullopt;
    }

    float SceneView::temporal_motion_divisor() const {
        if (surface_mode != render::SurfaceMode::lit || (display_flags & render::display_facing)) {
            return 0;
        }
        return bf_temporal_motion_divisor;
    }

    void SceneView::set_display(render::SurfaceMode mode, std::uint32_t flags) {
        if (mode == render::SurfaceMode::wire && !wire_available()) {
            return;
        }
        if (surface_mode != mode || display_flags != flags) {
            const float previous_divisor = temporal_motion_divisor();
            surface_mode = mode;
            display_flags = flags;
            if (previous_divisor != temporal_motion_divisor()) {
                reset_plan();
            } else {
                ++view_revision;
            }
        }
    }

    bool SceneView::freeze_render(VkExtent2D extent, preview::RenderInput &result, diagnostics::Failure &error) const {
        if (!document || !shown || !extent.width || !extent.height ||
            current_renderer() !=
                document->geometry.scene->pipeline->resolve_renderer(*document->geometry.scene, renderer)) {
            error = {"missing_view", "Wait until the requested scene is ready before rendering"};
            return false;
        }
        const auto view = camera(extent);
        auto frozen = *document;
        frozen.camera = preview::RenderCamera{view.view_projection, view.inverse, view.eye};
        frozen.lighting = view.lighting;
        frozen.environment = view.lighting.environment_enabled ? environment : render::EnvironmentInput{};
        frozen.surface_mode = view.mode;
        if (mesh_states) {
            frozen.mesh_states = *mesh_states;
        }
        result = std::move(frozen);
        return true;
    }

    struct SceneView::CameraBasis {
        render::Point3 target, eye, back, right, up;
        float distance = 1.0F;
    };

    SceneView::CameraBasis SceneView::camera_basis(float aspect) const {
        const bool y_up = document && document->geometry.scene &&
            document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y;
        const float distance =
            render::camera_frame_distance(aspect,
                focus_radius,
                render::CameraLens{}.near_meters * document->geometry.scene->display_units_per_meter(),
                fov) *
            distance_scale;
        const float east = std::cos(elevation) * std::cos(angle);
        const float horizontal = std::cos(elevation) * std::sin(angle);
        const float vertical = std::sin(elevation);
        const render::Point3 back{east, y_up ? vertical : horizontal, y_up ? horizontal : vertical};
        const render::Point3 right = y_up ? render::Point3{std::sin(angle), 0.0F, -std::cos(angle)}
                                          : render::Point3{-std::sin(angle), std::cos(angle), 0.0F};
        const render::Point3 up{back[1] * right[2] - back[2] * right[1],
            back[2] * right[0] - back[0] * right[2],
            back[0] * right[1] - back[1] * right[0]};
        CameraBasis basis{{}, {}, back, right, up, distance};
        for (std::size_t axis = 0; axis < center.size(); ++axis) {
            basis.target[axis] = center[axis] + offset[axis];
            basis.eye[axis] = basis.target[axis] + back[axis] * distance;
        }
        return basis;
    }

    render::FrameSnapshot SceneView::camera(VkExtent2D extent) const {
        render::FrameSnapshot frame;
        const auto aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
        const auto basis = camera_basis(aspect);
        const auto &source = *document->geometry.scene;
        frame.eye = basis.eye;
        const bool bf = source.pipeline->kind() == pipeline::Kind::bf;
        if (source.effects || bf) {
            frame.effect_time_seconds = effect_time();
            if (bf) {
                frame.material_time_seconds = frame.effect_time_seconds;
            }
            if (source.effects && source.effects->preview_bounds) {
                frame.effect_generation = playback_generation;
                frame.effect_stop_seconds = stop_emission;
                frame.effect_component = solo_component;
            }
        }
        const auto clip = preview::map_clipping(document->snapshot.get(),
            render::camera_clipping({}, source.display_units_per_meter(), frame.eye, center, radius)
                .value_or(render::CameraClipping{radius * 0.001F, basis.distance + 2.0F * radius}));
        auto projection = render::preview_projection(aspect, clip, fov);
        if (camera_axis >= 0) {
            const float half_height = basis.distance * std::tan(fov * std::numbers::pi_v<float> / 360.F);
            projection = {};
            projection[0] = 1.0F / (half_height * aspect);
            projection[5] = 1.0F / half_height;
            projection[10] = 1.0F / (clip.far_plane - clip.near_plane);
            projection[14] = clip.far_plane * projection[10];
            projection[15] = 1.0F;
        }
        frame.view_projection = render::multiply(projection, render::look_at(frame.eye, basis.target, basis.up));
        frame.inverse = render::inverse(frame.view_projection).value_or(render::identity_matrix);
        frame.lighting = source.view_lighting(source.map_environment_row(frame.eye), lighting, exposure_compensation);
        preview::orient_lighting(frame.lighting, basis.back);
        frame.pose = pose.get();
        frame.continuity = {0, camera_axis};
        frame.mode = surface_mode;
        frame.display_flags = display_flags;
        frame.selected_bone = highlighted_bone;
        frame.bone_opacity = bone_opacity;
        frame.collision_selection = collision_selection;
        frame.collision_only = collision_only;
        return frame;
    }

    void SceneView::prepare(VkExtent2D extent, const render::FrameSnapshot &frame) {
        pipeline::SceneView view;
        view.continuous_frames = true;
        view.compilation = services.compilation;
        view.renderer = renderer;
        const auto &input = pending_input ? pending_input : document;
        if (input->geometry.scene->pipeline->kind() == pipeline::Kind::bf) {
            view.bf_temporal_motion_divisor = temporal_motion_divisor();
            view.bf_motion_shutter = motion_shutter();
            view.bf_circular_dof = circular_dof();
        }
        if (!input->geometry.scene->owns_lighting()) {
            view.auto_exposure = frame.lighting.asset_meter;
            if (frame.lighting.environment_enabled) {
                view.environment = environment.environment;
            }
        }
        view.device_programs = services.programs;
        view.extent = extent;
        view.values.view_projection = frame.view_projection;
        view.values.inverse_view_projection = frame.inverse;
        view.values.camera_exposure = {frame.eye[0], frame.eye[1], frame.eye[2], frame.lighting.exposure};
        view.values.light_count[1] = 1;
        view.lights.assign(frame.lighting.lights.begin(), frame.lighting.lights.begin() + frame.lighting.count);
        view.screen_occlusion = input->geometry.scene->pipeline->kind() == pipeline::Kind::ff;
        progress = std::make_shared<render::PassPlan::Progress>();
        preparation.begin({services.context,
            input->geometry.scene,
            input->geometry.images,
            std::move(view),
            2,
            services.staging,
            shown && input->geometry.scene == document->geometry.scene ? shown->scene : nullptr,
            progress});
        requested = extent;
    }

    void SceneView::update_preparation() {
        first_frame_ready |= load_stage() == LoadStage::ready;
        std::optional<preview::ScenePreparation::Result> result;
        if (!preparation.collect(result, failure)) {
            retire_candidate();
            return;
        }
        if (result && result->ticket == preparation.ticket()) {
            candidate = std::make_shared<Execution>(std::move(result->viewport));
        }
        if (!candidate) {
            return;
        }
        if (!candidate->failure.code.empty()) {
            failure = candidate->failure;
            retire_candidate();
            return;
        }
        if (candidate->upload && !candidate->upload->retired()) {
            return;
        }
        if (candidate->scene->execution().ready() && !validating) {
            preparation.begin_validation([document = pending_input ? pending_input : document, input = environment](
                                             diagnostics::Failure &failure) {
                return document->verify_sources(failure) && input.verify(failure);
            });
            validating = true;
        }
        bool verified = false;
        if (!preparation.collect_validation(verified, failure)) {
            retire_candidate();
            validating = false;
            return;
        }
        if (verified) {
            candidate->scene->execution().publish_shared_resources();
            if (pending_input && pending_input->geometry.map_commitment) {
                pending_input->geometry.map_commitment->adjust(0);
            }
            if (pending_input) {
                ++view_revision;
                if (shown && document->snapshot && preview::streams_map_geometry(*document->snapshot)) {
                    shown->retired_input = std::move(document);
                    if (shown != displayed_frame.owner) {
                        retiring_frames.push_back(std::move(shown));
                    }
                }
                document = std::move(pending_input);
            }
            shown = std::move(candidate);
            validating = false;
        }
    }

    void SceneView::remember_displayable_frame() {
        if (!shown) {
            return;
        }
        // 执行器切换等待首帧退休。同一执行器已提交的图像由同一 Vulkan 队列按序采样。
        const bool continuing = displayed_frame.owner == shown;
        for (std::uint32_t index = 0; index < shown->slots.size(); ++index) {
            const auto &slot = shown->slots[index];
            if (slot.texture && slot.rendering && (continuing || slot.rendering->retired()) &&
                slot.frame.number > displayed_frame.number) {
                if (displayed_frame.owner && displayed_frame.owner != shown && displayed_frame.owner->retired_input) {
                    retiring_frames.push_back(std::move(displayed_frame.owner));
                }
                displayed_frame = {shown, index, slot.frame.number};
            }
        }
    }

    void SceneView::frame_view(bool overview) {
        offset = {};
        focus_radius = radius;
        fov = 45.0F;
        if (document && document->geometry.map_focus) {
            camera_axis = -1;
            if (overview) {
                angle = -0.9F;
                elevation = 0.5F;
            } else {
                const auto &focus = *document->geometry.map_focus;
                const auto &direction = focus.eye_direction;
                const bool y_up = document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y;
                angle = std::atan2(direction[y_up ? 2 : 1], direction[0]);
                elevation = std::asin(std::clamp(direction[y_up ? 1 : 2], -1.f, 1.f));
                focus_radius = focus.radius;
                for (std::size_t axis = 0; axis < center.size(); ++axis) {
                    offset[axis] = focus.center[axis] - center[axis];
                }
            }
        }
        distance_scale = 1.0F;
        ++view_revision;
    }

    void SceneView::stop_navigation() {
        if (relative_window) {
            if (auto *window = SDL_GetWindowFromID(relative_window)) {
                SDL_SetWindowRelativeMouseMode(window, false);
            }
            relative_window = 0;
        }
        drag_button = -1;
    }

    void SceneView::finish_frame() {
        if (last_draw_frame != ImGui::GetFrameCount()) {
            stop_navigation();
        }
    }

    void SceneView::navigate(ImVec2 origin, ImVec2 area, bool controls_hovered) {
        const auto &io = ImGui::GetIO();
        const bool hovered = !controls_hovered && !ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered() &&
            ImGui::IsMouseHoveringRect(origin, {origin.x + area.x, origin.y + area.y});
        if (hovered && drag_button == ImGuiMouseButton_Left && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
            io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < io.MouseDragThreshold * io.MouseDragThreshold) {
            pick(origin, area);
        }
        if (drag_button >= 0 &&
            (!ImGui::IsMouseDown(drag_button) || ImGui::IsKeyPressed(ImGuiKey_Escape) || !ImGui::IsWindowFocused() ||
                (relative_window && SDL_GetKeyboardFocus() != SDL_GetWindowFromID(relative_window)))) {
            stop_navigation();
            return;
        }
        if (hovered && drag_button < 0) {
            for (const auto button : {ImGuiMouseButton_Right, ImGuiMouseButton_Middle, ImGuiMouseButton_Left}) {
                if (!ImGui::IsMouseClicked(button)) {
                    continue;
                }
                ImGui::SetWindowFocus();
                drag_button = button;
                if (button == ImGuiMouseButton_Right) {
                    const auto id = static_cast<SDL_WindowID>(
                        reinterpret_cast<std::uintptr_t>(ImGui::GetWindowViewport()->PlatformHandle));
                    if (auto *window = id ? SDL_GetWindowFromID(id) : nullptr;
                        window && SDL_SetWindowRelativeMouseMode(window, true)) {
                        relative_window = id;
                        SDL_GetRelativeMouseState(nullptr, nullptr);
                    }
                }
                break;
            }
        }
        if (ImGui::IsWindowFocused() && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
            frame_view(io.KeyShift);
        }
        if (io.MouseWheel != 0.0F) {
            if (drag_button == ImGuiMouseButton_Right) {
                movement_speed = std::clamp(movement_speed * std::exp(io.MouseWheel * 0.23F), 0.01F, 32.0F);
            } else if (hovered) {
                distance_scale = std::clamp(distance_scale * std::exp(-io.MouseWheel * 0.12F), 0.1F, 15.0F);
                ++view_revision;
            }
        }
        if (drag_button < 0) {
            return;
        }
        ImGui::SetNextFrameWantCaptureMouse(true);
        auto delta = io.MouseDelta;
        if (relative_window) {
            SDL_GetRelativeMouseState(&delta.x, &delta.y);
        }
        const auto aspect = area.x / area.y;
        auto basis = camera_basis(aspect);
        const bool looking = drag_button == ImGuiMouseButton_Right;
        const bool y_up = document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y;
        if ((drag_button == ImGuiMouseButton_Left || looking) && (delta.x != 0.0F || delta.y != 0.0F)) {
            // Y-up 的方位角增大时，视线沿相机右向转动；Z-up 的方位角方向相反。
            const float yaw_delta = delta.x * 0.01F;
            angle += looking && y_up ? yaw_delta : -yaw_delta;
            elevation = std::clamp(elevation + delta.y * 0.01F, -1.5F, 1.5F);
            camera_axis = -1;
            if (looking) {
                const auto rotated = camera_basis(aspect);
                for (std::size_t axis = 0; axis < offset.size(); ++axis) {
                    offset[axis] += (basis.back[axis] - rotated.back[axis]) * basis.distance;
                }
                basis = rotated;
            }
            ++view_revision;
        } else if (drag_button == ImGuiMouseButton_Middle && (delta.x != 0.0F || delta.y != 0.0F)) {
            const float units_per_pixel =
                2.0F * basis.distance * std::tan(fov * std::numbers::pi_v<float> / 360.F) / area.y;
            for (std::size_t axis = 0; axis < offset.size(); ++axis) {
                offset[axis] += (basis.up[axis] * delta.y - basis.right[axis] * delta.x) * units_per_pixel;
            }
            ++view_revision;
        }
        if (!looking) {
            return;
        }
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        const float right = float(ImGui::IsKeyDown(ImGuiKey_D)) - float(ImGui::IsKeyDown(ImGuiKey_A));
        const float forward = float(ImGui::IsKeyDown(ImGuiKey_W)) - float(ImGui::IsKeyDown(ImGuiKey_S));
        const float up = float(ImGui::IsKeyDown(ImGuiKey_E)) - float(ImGui::IsKeyDown(ImGuiKey_Q));
        const int up_axis = y_up ? 1 : 2;
        auto movement = render::Point3{};
        for (std::size_t axis = 0; axis < movement.size(); ++axis) {
            movement[axis] = basis.right[axis] * right - basis.back[axis] * forward;
        }
        movement[up_axis] += up;
        const float length = std::hypot(movement[0], movement[1], movement[2]);
        if (length > 0.0F) {
            const float speed = focus_radius * movement_speed * std::min(io.DeltaTime, 0.05F) / length;
            for (std::size_t axis = 0; axis < offset.size(); ++axis) {
                offset[axis] += movement[axis] * speed;
            }
            camera_axis = -1;
            ++view_revision;
        }
        const auto label = localization::render(
            localization::message("ui.PreviewTab.flight_speed", {std::format("{:.2g}", movement_speed)}), language);
        ImGui::GetWindowDrawList()->AddText(
            {origin.x + 12.0F, origin.y + area.y - ImGui::GetTextLineHeightWithSpacing()},
            ImGui::GetColorU32(ui::viewport_foreground),
            label.c_str());
    }

    void SceneView::draw_axes(ImVec2 origin, float scale, const CameraBasis &basis) {
        auto &draw = *ImGui::GetWindowDrawList();
        const std::array ink{IM_COL32(235, 123, 131, 255), IM_COL32(151, 205, 121, 255), IM_COL32(122, 175, 240, 255)};
        const std::array labels{"X", "Y", "Z"};
        std::array order{0, 1, 2, 3, 4, 5};
        const auto depth = [&](int axis) {
            return basis.back[axis / 2] * (axis % 2 ? -1.0F : 1.0F);
        };
        std::ranges::sort(order, std::greater{}, depth);
        const auto hit = [&](int axis) {
            const float direction = (axis % 2 ? -1.0F : 1.0F) * 25.0F * scale;
            return ImVec2{origin.x + basis.right[axis / 2] * direction, origin.y - basis.up[axis / 2] * direction};
        };
        std::array<bool, 6> hovered_axes{};
        int clicked_axis = -1;
        for (const auto axis : order) {
            const auto point = hit(axis);
            const float radius = (axis % 2 ? 6.0F : 9.0F) * scale;
            ImGui::SetCursorScreenPos({point.x - radius, point.y - radius});
            ImGui::PushID(axis);
            const bool clicked = ImGui::InvisibleButton("##axis", {2.0F * radius, 2.0F * radius});
            hovered_axes[axis] = ImGui::IsItemHovered();
            if (clicked) {
                clicked_axis = axis;
            }
            const auto label = std::string(axis % 2 ? "−" : "+") + labels[axis / 2];
            const auto hint =
                localization::render(localization::message("ui.PreviewTab.align_axis", {label}), language);
            ImGui::SetItemTooltip("%s", hint.c_str());
            ImGui::PopID();
        }
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            const auto axis = *it;
            if (axis % 2 == 0) {
                draw.AddLine(origin, hit(axis), ink[axis / 2], 1.5F * scale);
            }
        }
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            const auto axis = *it;
            const auto point = hit(axis);
            const float radius = (axis % 2 ? 6.0F : 9.0F) * scale;
            if (axis % 2) {
                draw.AddCircleFilled(point, radius, IM_COL32(21, 31, 47, 255));
                draw.AddCircle(point, radius, ink[axis / 2]);
            } else {
                draw.AddCircleFilled(point, radius, ink[axis / 2]);
            }
            if (hovered_axes[axis] || camera_axis == axis) {
                draw.AddCircle(point, radius + scale, IM_COL32(236, 244, 255, 255));
            }
            const char *glyph = axis % 2 ? "−" : labels[axis / 2];
            const auto glyph_size = ImGui::CalcTextSize(glyph);
            draw.AddText({point.x - glyph_size.x / 2.0F, point.y - glyph_size.y / 2.0F},
                axis % 2 ? ink[axis / 2] : IM_COL32(23, 35, 52, 255),
                glyph);
            if (clicked_axis == axis) {
                const int selected = camera_axis == axis ? (axis ^ 1) : axis;
                constexpr float pi = std::numbers::pi_v<float>;
                const bool y_up = document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y;
                const int dimension = selected / 2;
                const bool negative = selected % 2 != 0;
                if (dimension == (y_up ? 1 : 2)) {
                    elevation = negative ? -pi / 2 : pi / 2;
                    angle = -pi / 2;
                } else {
                    elevation = 0;
                    angle = dimension == 0 ? (negative ? pi : 0.0F) : (negative ? -pi / 2 : pi / 2);
                }
                camera_axis = selected;
                ++view_revision;
            }
        }
    }

    void SceneView::highlight_bone(std::optional<std::uint32_t> index) {
        if (highlighted_bone != index) {
            highlighted_bone = index;
            ++view_revision;
        }
    }

    std::optional<std::uint32_t> SceneView::take_bone_pick() {
        return std::exchange(picked_bone, std::nullopt);
    }

    bool SceneView::take_collision_pick() {
        return std::exchange(picked_collision, false);
    }

    void SceneView::select_collision(std::uint32_t index) {
        if (!document || !document->geometry.scene || !document->geometry.scene->collision) {
            return;
        }
        const auto &layer = *document->geometry.scene->collision;
        if (index > layer.draws.size()) {
            return;
        }
        collision_selection = index;
        if (index && !layer.vertices.empty() && !collision_only) {
            if (layer.source->model_from_physics) {
                display_flags |= render::display_collision;
            } else {
                collision_only = true;
            }
        }
        ++view_revision;
    }

    /// @brief 在单击时按当前姿态投影；线段用逻辑像素容差，三角形用反向深度选最近面。
    void SceneView::pick(ImVec2 origin, ImVec2 area) {
        if (!shown || !document || !document->geometry.scene || !requested.width || !requested.height) {
            return;
        }
        const auto &scene = *document->geometry.scene;
        const auto transform = render::multiply(camera(requested).view_projection, scene.display_model);
        const auto mouse = ImGui::GetMousePos();
        struct Point {
            float x, y, z;
        };
        const auto project = [&](float x, float y, float z) {
            const auto row = [&](int i) {
                return transform[i] * x + transform[4 + i] * y + transform[8 + i] * z + transform[12 + i];
            };
            const auto w = row(3);
            if (w <= 0.F) {
                return Point{0, 0, -1};
            }
            return Point{origin.x + (1.F + row(0) / w) * area.x * .5F - mouse.x,
                origin.y + (1.F - row(1) / w) * area.y * .5F - mouse.y,
                row(2) / w};
        };
        const auto valid = [](Point p) {
            return p.z >= 0 && p.z <= 1;
        };
        float best = 7.F * ImGui::GetWindowViewport()->DpiScale;
        float depth = -1;
        const auto segment = [&](Point a, Point b) {
            if (!valid(a) || !valid(b)) {
                return false;
            }
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float t = std::clamp(-(a.x * dx + a.y * dy) / std::max(.0001F, dx * dx + dy * dy), 0.F, 1.F);
            const float distance = std::hypot(a.x + t * dx, a.y + t * dy);
            const float z = std::lerp(a.z, b.z, t);
            if (distance > best || (distance == best && z <= depth)) {
                return false;
            }
            best = distance;
            depth = z;
            return true;
        };
        if (!collision_only && (display_flags & render::display_skeleton)) {
            const auto &skeleton = pose ? pose->skeleton : scene.skeleton;
            const auto roots = skeleton.joints.size() - skeleton.bones.size();
            for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
                const auto &m = skeleton.joints[i].transform;
                const auto p = project(m[12], m[13], m[14]);
                auto start = p;
                if (i >= roots) {
                    const auto &bone = skeleton.bones[i - roots].transform;
                    if (bone[8] != 0 || bone[9] != 0 || bone[10] != 0) {
                        start = project(bone[12], bone[13], bone[14]);
                    }
                }
                if (segment(start, p)) {
                    picked_bone = static_cast<std::uint32_t>(i);
                }
            }
            if (picked_bone) {
                highlight_bone(picked_bone);
                return;
            }
        }
        if (!scene.collision || !(collision_only || (display_flags & render::display_collision))) {
            return;
        }
        const auto &layer = *scene.collision;
        const auto vertex = [&](std::size_t i) {
            const auto &p = layer.vertices[i];
            return project(p[0], p[1], p[2]);
        };
        std::uint32_t selected = 0;
        const auto cross = [](Point a, Point b) {
            return a.x * b.y - a.y * b.x;
        };
        for (std::uint32_t i = 0; i < layer.draws.size(); ++i) {
            const auto &draw = layer.draws[i];
            for (std::uint32_t n = 0; n < draw.triangles; n += 3) {
                const auto a = vertex(draw.first + n), b = vertex(draw.first + n + 1), c = vertex(draw.first + n + 2);
                if (!valid(a) || !valid(b) || !valid(c)) {
                    continue;
                }
                const float u = cross(b, c), v = cross(c, a), w = cross(a, b), sum = u + v + w;
                if (sum == 0 || u * sum < 0 || v * sum < 0 || w * sum < 0) {
                    continue;
                }
                const float z = (u * a.z + v * b.z + w * c.z) / sum;
                if (z > depth) {
                    depth = z;
                    selected = i + 1;
                }
            }
            if (draw.lines && segment(vertex(draw.first + draw.triangles), vertex(draw.first + draw.triangles + 1))) {
                selected = i + 1;
            }
        }
        select_collision(selected);
        picked_collision = selected != 0;
    }

    bool SceneView::request_environment() {
        const auto &rig = lighting_options.rigs[lighting_options.preset];
        const int studio = rig.environment ? rig.studio : -1;
        if (requested_studio == studio && (!rig.environment || requested_hdr == rig.hdr_path)) {
            return false;
        }
        environment_task.cancel();
        environment_task = {};
        environment = {};
        environment_failure = {};
        requested_studio = studio;
        requested_hdr = rig.hdr_path;
        if (rig.environment) {
            if (requested_hdr.empty() && (*services.studios)[studio].environment) {
                environment = (*services.studios)[studio];
                return true;
            }
            std::optional<std::filesystem::path> path;
            if (!requested_hdr.empty() && !io::decode_path(requested_hdr, path.emplace(), environment_failure)) {
                return true;
            }
            start_environment(std::move(path), studio);
        }
        return true;
    }

    void SceneView::start_environment(std::optional<std::filesystem::path> path, int studio) {
        environment_task.cancel();
        environment_failure = {};
        environment_task = environment_jobs.launch("desktop.load-environment",
            [studio, path = std::move(path), memory = services.jobs.memory_budget()](
                jobs::TaskContext &task) -> tasks::Result<render::EnvironmentInput> {
            diagnostics::Failure failure;
            render::EnvironmentInput input;
            if (!render::load_environment(path, memory, input, failure, task.stop_token(), studio)) {
                return failure;
            }
            return input;
        });
    }

    void SceneView::poll_environment() {
        if (environment_dialog) {
            std::filesystem::path path;
            if (environment_dialog->take(path, environment_failure)) {
                environment_dialog.reset();
                if (!path.empty()) {
                    auto options = lighting_options;
                    auto &rig = options.rigs[options.preset];
                    if (io::encode_path(path, rig.hdr_path, environment_failure)) {
                        rig.environment = true;
                        requested_studio = -1;
                        set_lighting(options);
                    }
                }
            }
        }
        if (!environment_task.valid() || !environment_task.ready()) {
            return;
        }
        auto result = environment_task.get();
        environment_task = {};
        if (!result) {
            environment_failure = result.error();
            return;
        }
        if (!result.value().verify(environment_failure)) {
            return;
        }
        if (!document || !document->geometry.scene || document->geometry.scene->owns_lighting()) {
            return;
        }
        environment = std::move(result).value();
        if (!environment.path) {
            (*services.studios)[environment.studio] = environment;
        }
        reset_plan();
    }

    void SceneView::reset_plan() {
        failure = {};
        preparation.cancel();
        progress.reset();
        retire_candidate();
        validating = false;
        requested = {};
        ++view_revision;
    }

    void SceneView::draw_lighting() {
        const auto text = [this](std::string_view id) {
            return localization::translate(id, language);
        };
        auto options = lighting_options;
        constexpr int count = static_cast<int>(preview::lighting_presets.size());
        auto name = [&](int i) {
            return i < count ? text("light.preset_" + std::string(preview::lighting_presets[i]))
                             : options.rigs[i].label;
        };
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12);
        if (ImGui::BeginCombo("##preset", name(options.preset).c_str())) {
            for (int i = 0; i < static_cast<int>(options.rigs.size()); ++i) {
                ImGui::PushID(i);
                if (ImGui::Selectable(name(i).c_str(), options.preset == i)) {
                    options.preset = i;
                    light_index = 0;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (options.preset < count) {
            if (ImGui::Button(text("ui.LightingPane.reset").c_str())) {
                options.rigs[options.preset] = preview::default_lighting().rigs[options.preset];
                light_index = 0;
            }
        } else if (ImGui::Button(text("light.remove").c_str())) {
            options.rigs.erase(options.rigs.begin() + options.preset);
            options.preset = 0;
        }
        ImGui::InputTextWithHint("##newPreset", text("light.name").c_str(), &preset_name);
        ImGui::SameLine();
        ImGui::BeginDisabled(preset_name.find_first_not_of(" ") == std::string::npos || options.rigs.size() >= 128 ||
            std::ranges::any_of(options.rigs, [&](const auto &r) {
            return r.label == preset_name;
        }));
        bool save = ImGui::Button(text("light.copy").c_str());
        ImGui::EndDisabled();
        if (save) {
            auto copy = options.rigs[options.preset];
            copy.label = preset_name;
            options.preset = static_cast<int>(options.rigs.size());
            options.rigs.push_back(std::move(copy));
        }
        const bool persist = ImGui::Button(text("light.persist").c_str());
        if ((save || persist) && services.save_lighting) {
            if (services.save_lighting(options, save_failure)) {
                preset_name.clear();
                save_failure = {};
            } else {
                options = lighting_options;
            }
        }
        if (!save_failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(save_failure.message, language).c_str());
        }
        auto &rig = options.rigs[options.preset];
        ImGui::Checkbox(text("light.follow").c_str(), &rig.follow_camera);
        if (current_pipeline() == pipeline::Kind::ff) {
            ImGui::Checkbox(text("light.meter").c_str(), &rig.auto_exposure);
        }
        ImGui::SliderFloat("EV", &rig.exposure, -8, 8);
        auto &lights = rig.lights;
        light_index = std::clamp(light_index, 0, std::max(0, static_cast<int>(lights.size()) - 1));
        if (ImGui::CollapsingHeader(text("ui.LightingPane.select_light").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!lights.empty()) {
                if (ImGui::BeginCombo("##lights", lights[light_index].name.c_str())) {
                    for (int i = 0; i < static_cast<int>(lights.size()); ++i) {
                        ImGui::PushID(i);
                        if (ImGui::Selectable(lights[i].name.c_str(), i == light_index)) {
                            light_index = i;
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                if (ImGui::Button(text("ui.LightingPane.delete").c_str())) {
                    lights.erase(lights.begin() + light_index);
                    light_index = std::max(0, light_index - 1);
                }
            }
            ImGui::BeginDisabled(lights.size() >= preview::max_stored_lights ||
                std::ranges::count(lights, true, &preview::LightOptions::enabled) >= render::max_scene_lights);
            for (bool area : {false, true}) {
                if (area) {
                    ImGui::SameLine();
                }
                if (ImGui::Button(
                        text(area ? "ui.LightingPane.area_light" : "ui.LightingPane.directional_light").c_str())) {
                    light_index = static_cast<int>(lights.size());
                    auto &light = lights.emplace_back();
                    light.area = area;
                    light.name = text(area ? "light.softbox" : "light.sun") + " " + std::to_string(light_index + 1);
                }
            }
            ImGui::EndDisabled();
        }
        const auto slider = [&](std::string_view key, float &value, float low, float high) {
            ImGui::SliderFloat(text(key).c_str(), &value, low, high, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        };
        if (!lights.empty() &&
            ImGui::CollapsingHeader(text("ui.LightingPane.properties").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            auto &light = lights[light_index];
            ImGui::InputText(text("ui.LightingPane.light_name").c_str(), &light.name);
            ImGui::BeginDisabled(!light.enabled &&
                std::ranges::count(lights, true, &preview::LightOptions::enabled) >= render::max_scene_lights);
            ImGui::Checkbox(text("ui.LightingPane.enabled").c_str(), &light.enabled);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Checkbox(text("ui.LightingPane.area_light_2").c_str(), &light.area);
            ImGui::ColorEdit3(text("ui.LightingPane.color").c_str(), light.color.data(), ImGuiColorEditFlags_NoOptions);
            slider("ui.LightingPane.intensity", light.intensity, 0, 30);
            slider("ui.LightingPane.azimuth", light.azimuth, -180, 180);
            slider("ui.LightingPane.elevation", light.elevation, -90, 90);
            if (light.area) {
                slider("ui.LightingPane.distance", light.distance, 1.2F, 10);
                slider("ui.LightingPane.width", light.width, .1F, 10);
                slider("ui.LightingPane.height", light.height, .1F, 10);
            }
        }
        if (ImGui::CollapsingHeader(text("ui.LightingPane.hdr_environment").c_str(),
                rig.environment ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
            ImGui::Checkbox(text("ui.LightingPane.environment_lighting").c_str(), &rig.environment);
            constexpr std::array studios{
                "light.studio0", "light.studio1", "light.studio2", "light.studio3", "light.studio4", "light.studio5"};
            if (ImGui::BeginCombo(
                    "##studio", rig.hdr_path.empty() ? text(studios[rig.studio]).c_str() : rig.hdr_path.c_str())) {
                for (int i = 0; i < static_cast<int>(studios.size()); ++i) {
                    if (ImGui::Selectable(text(studios[i]).c_str(), rig.hdr_path.empty() && rig.studio == i)) {
                        rig.hdr_path.clear();
                        rig.studio = i;
                        rig.environment = true;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::BeginDisabled(environment_dialog || environment_task.valid());
            if (ImGui::Button(text("ui.LightingPane.select_hdr").c_str())) {
                environment_dialog = FolderDialog::open_hdr();
            }
            ImGui::EndDisabled();
            slider("ui.LightingPane.rotation", rig.angle, -180, 180);
            slider("ui.LightingPane.brightness", rig.strength, 0, 10);
            slider("light.diffuse", rig.diffuse_gain, 0, 4);
            slider("light.specular", rig.specular_gain, 0, 4);
        }
        constexpr std::array modes{"light.none", "light.solid", "light.gradient", "light.hdri"};
        if (!rig.environment) {
            rig.background = false;
        }
        const int mode = rig.background ? 3 : rig.backdrop;
        if (ImGui::BeginCombo(text("light.backdrop").c_str(), text(modes[mode]).c_str())) {
            for (int i = 0; i < static_cast<int>(modes.size()); ++i) {
                if (ImGui::Selectable(text(modes[i]).c_str(), mode == i)) {
                    rig.background = i == 3;
                    if (rig.background) {
                        rig.environment = true;
                    } else {
                        rig.backdrop = i;
                    }
                }
            }
            ImGui::EndCombo();
        }
        if (!rig.background && rig.backdrop) {
            ImGui::ColorEdit3(text("light.top").c_str(), rig.top.data());
            if (rig.backdrop == 2) {
                ImGui::ColorEdit3(text("light.bottom").c_str(), rig.bottom.data());
            }
        }
        slider("light.bg_gain", rig.background_gain, 0, 4);
        if (environment_task.valid()) {
            ImGui::TextUnformatted(text("ui.LightingPane.preparing_hdr_environment").c_str());
        } else if (!environment_failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(environment_failure.message, language).c_str());
        }
        ImGui::PopItemWidth();
        if (options != lighting_options) {
            set_lighting(options);
        }
    }

    double SceneView::effect_time() const {
        return frozen_effect_time.value_or(playback_offset + (ImGui::GetTime() - playback_origin) * playback_speed);
    }

    void SceneView::draw_effect_controls() {
        const auto text = [this](std::string_view key) {
            return localization::translate(key, language);
        };
        const auto now = effect_time();
        const auto resume = [&](double value) {
            playback_origin = ImGui::GetTime();
            playback_offset = value;
            frozen_effect_time.reset();
            ++view_revision;
        };
        if (ui::tool_button("##pause-effect",
                frozen_effect_time ? ui::Icon::play : ui::Icon::pause,
                text(frozen_effect_time ? "ui.Effect.play" : "ui.Effect.pause").c_str())) {
            if (frozen_effect_time) {
                resume(now);
            } else {
                frozen_effect_time = now;
                ++view_revision;
            }
        }
        ImGui::SameLine();
        if (ui::tool_button("##step-effect", ui::Icon::next, text("ui.Effect.step").c_str())) {
            frozen_effect_time = (std::floor(now * 60. + 1e-6) + 1.) / 60.;
            ++view_revision;
        }
        ImGui::SameLine();
        if (ui::tool_button("##restart-effect", ui::Icon::refresh, text("ui.Effect.restart").c_str())) {
            stop_emission.reset();
            ++playback_generation;
            resume(0);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(stop_emission.has_value());
        if (ImGui::Button(text("ui.Effect.stop").c_str())) {
            stop_emission = now;
            ++view_revision;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        float time = static_cast<float>(now);
        const auto sampled = frame_state();
        ImGui::BeginDisabled(!sampled.particle_focus);
        if (ImGui::Button(text("ui.Effect.focus").c_str()) && sampled.particle_focus) {
            const auto &target = *sampled.particle_focus;
            set_camera({}, {}, 1.f, 35.f, preview::PreparedGeometry::MapFocus{target.center, target.radius * 1.6f});
            frozen_effect_time = sampled.particle_time;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(text("ui.Effect.reset").c_str())) {
            frame_view();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.5f);
        if (ImGui::DragFloat("##effect-seconds", &time, 1.f / 60, 0, 1e9f, "%.3f s", ImGuiSliderFlags_AlwaysClamp)) {
            frozen_effect_time = std::max(0.f, time);
            ++view_revision;
        }
        ImGui::SetItemTooltip("%s", text("ui.Effect.seek").c_str());
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.f);
        float speed = static_cast<float>(playback_speed);
        if (ImGui::DragFloat("##effect-speed", &speed, .01f, .01f, 8.f, "%.2fx", ImGuiSliderFlags_AlwaysClamp)) {
            playback_speed = speed;
            if (!frozen_effect_time) {
                resume(now);
            }
        }
        ImGui::SameLine();
        const auto all = text("ui.Effect.all");
        ImGui::SetNextItemWidth(
            ImGui::CalcTextSize(all.c_str()).x + ImGui::GetFrameHeight() + 2.f * ImGui::GetStyle().FramePadding.x);
        const auto label = solo_component ? std::format("#{}", *solo_component) : all;
        if (ImGui::BeginCombo("##effect-component", label.c_str())) {
            if (ImGui::Selectable(all.c_str(), !solo_component)) {
                solo_component.reset();
                ++view_revision;
            }
            for (auto index : document->geometry.scene->effects->preview_components) {
                if (ImGui::Selectable(std::format("#{}", index).c_str(), solo_component == index)) {
                    solo_component = index;
                    ++view_revision;
                }
            }
            ImGui::EndCombo();
        }
    }

    bool SceneView::draw_controls(ImVec2 origin, ImVec2 area, const std::function<void()> &render_options) {
        const auto scale = ImGui::GetWindowViewport()->DpiScale;
        const auto text = [this](std::string_view id) {
            return localization::translate(id, language);
        };
        bool hovered = false;
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, ImVec4{.66F, .72F, .8F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{.19F, .25F, .33F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4{.24F, .31F, .41F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4{.26F, .35F, .47F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4{.29F, .49F, .72F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4{.32F, .53F, .78F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_CheckMark, ui::viewport_foreground);
        ImGui::PushStyleColor(ImGuiCol_CheckboxSelectedBg, ImVec4{.18F, .37F, .64F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{.35F, .42F, .52F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, ImVec4{.23F, .36F, .53F, 1.F});
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{.16F, .22F, .3F, .95F});
        ImGui::PushStyleColor(ImGuiCol_Text, ui::viewport_foreground);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.23F, 0.31F, 0.42F, 0.92F});
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.26F, 0.35F, 0.48F, 0.95F});
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4{0.12F, 0.16F, 0.22F, 1.0F});
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4{0.18F, 0.26F, 0.37F, 1.0F});
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4{0.23F, 0.31F, 0.42F, 1.0F});
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4{0.26F, 0.35F, 0.48F, 1.0F});
        if (document && document->geometry.scene) {
            ImGui::SetCursorScreenPos({origin.x + 6.0F * scale, origin.y + 5.0F * scale});
            constexpr std::array modes{"ui.RenderViewport.lit",
                "ui.RenderViewport.unlit",
                "ui.PreviewTab.wireframe",
                "ui.RenderViewport.geometry_normals"};
            const auto tools_origin = ImGui::GetCursorScreenPos();
            const float tool_height = ImGui::GetFrameHeight();
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            const auto &scene = *document->geometry.scene;
            const auto choices = scene.pipeline->renderers(scene);
            const auto active = scene.pipeline->resolve_renderer(scene, renderer);
            const bool show_rig = !scene.owns_lighting();
            const auto display_name = [](std::string_view id) {
                std::string label(id);
                for (auto &ch : label) {
                    if (ch >= 'a' && ch <= 'z') {
                        ch = static_cast<char>(ch - 'a' + 'A');
                    }
                }
                return label;
            };
            const auto renderer_label = display_name(active) + "###renderer";
            const float fixed_width = 3 * tool_height + 3 * gap + (show_rig ? tool_height + scale : 0.F) +
                (choices.size() > 1 ? ui::toolbar_button_width(renderer_label.c_str()) + gap : 0.F);
            const auto mode_label = text(modes[static_cast<std::size_t>(surface_mode)]) + "###surface";
            const float tool_width = fixed_width + ui::toolbar_button_width(mode_label.c_str());
            ImGui::GetWindowDrawList()->AddRectFilled(tools_origin,
                {tools_origin.x + tool_width, tools_origin.y + tool_height},
                IM_COL32(25, 34, 48, 225),
                5.F * scale);
            ImGui::BeginGroup();
            if (ui::toolbar_button(ui::Icon::display_mode, mode_label.c_str(), false)) {
                ImGui::OpenPopup("##surface-modes");
            }
            ImGui::SetNextWindowPos(
                {ImGui::GetItemRectMin().x, tools_origin.y + tool_height + 4.F * scale}, ImGuiCond_Appearing);
            if (ImGui::BeginPopup("##surface-modes")) {
                for (std::size_t mode = 0; mode < modes.size(); ++mode) {
                    if (static_cast<render::SurfaceMode>(mode) == render::SurfaceMode::wire && !wire_available()) {
                        continue;
                    }
                    if (ImGui::MenuItem(
                            text(modes[mode]).c_str(), nullptr, static_cast<std::size_t>(surface_mode) == mode)) {
                        set_display(static_cast<render::SurfaceMode>(mode), display_flags);
                    }
                    if (mode == static_cast<std::size_t>(render::SurfaceMode::normals)) {
                        ImGui::SetItemTooltip("%s", text("ui.RenderViewport.normal_surface_hint").c_str());
                    }
                }
                ImGui::EndPopup();
            }
            if (show_rig) {
                ImGui::SameLine(0, 1.F * scale);
                ImGui::BeginDisabled(surface_mode != render::SurfaceMode::lit);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.F);
                if (ImGui::ArrowButton("##mode-options", ImGuiDir_Down)) {
                    ImGui::OpenPopup("##lights");
                }
                ImGui::PopStyleVar();
                ImGui::EndDisabled();
                if (surface_mode == render::SurfaceMode::lit && ImGui::IsItemHovered()) {
                    ImGui::SetItemTooltip("%s", text("ui.LightingPane.lighting_and_environment").c_str());
                }
                ImGui::SetNextWindowPos(
                    {tools_origin.x, tools_origin.y + tool_height + 4.F * scale}, ImGuiCond_Appearing);
                ImGui::SetNextWindowSizeConstraints(
                    {320.F * scale, 0}, {420.F * scale, std::max(160.F * scale, area.y - 55.F * scale)});
                if (ImGui::BeginPopup("##lights")) {
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{7.F * scale, 5.F * scale});
                    draw_lighting();
                    ImGui::PopStyleVar();
                    ImGui::EndPopup();
                }
            }
            if (choices.size() > 1) {
                ImGui::SameLine();
                if (ui::toolbar_button(ui::Icon::game, renderer_label.c_str(), ImGui::IsPopupOpen("##renderers"))) {
                    ImGui::OpenPopup("##renderers");
                }
                if (ImGui::BeginPopup("##renderers")) {
                    const auto item = [&](std::string_view id, const std::string &label) {
                        if (ImGui::MenuItem(label.c_str(), nullptr, renderer == id) && renderer != id) {
                            set_renderer(id);
                        }
                    };
                    item("auto", text("ui.RenderViewport.renderer_auto") + " (" + display_name(choices.front()) + ")");
                    ImGui::Separator();
                    for (const auto id : choices) {
                        item(id, display_name(id));
                    }
                    ImGui::EndPopup();
                }
            }
            ImGui::SameLine();
            if (ui::tool_button("##render-options", ui::Icon::camera, text("ui.PreviewTab.render").c_str())) {
                ImGui::OpenPopup("##view-render-menu");
            }
            if (ImGui::BeginPopup("##view-render-menu")) {
                ImGui::SetNextItemWidth(160.F * scale);
                bool changed = ImGui::SliderFloat(
                    "##exposure", &exposure_compensation, -8.F, 8.F, "", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    exposure_compensation = 0.F;
                    changed = true;
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(72.F * scale);
                changed |= ImGui::DragFloat(text("ui.RenderViewport.exposure_compensation").c_str(),
                    &exposure_compensation,
                    .05F,
                    -8.F,
                    8.F,
                    "%.2f EV",
                    ImGuiSliderFlags_AlwaysClamp);
                if (changed) {
                    ++view_revision;
                }
                if (scene.pipeline->kind() == pipeline::Kind::bf) {
                    ImGui::BeginDisabled(
                        surface_mode != render::SurfaceMode::lit || (display_flags & render::display_facing));
                    float divisor = bf_temporal_motion_divisor;
                    ImGui::SetNextItemWidth(128.F * scale);
                    if (ImGui::InputFloat(text("ui.RenderViewport.bf_temporal_motion_divisor").c_str(),
                            &divisor,
                            0,
                            0,
                            "%.9g",
                            ImGuiInputTextFlags_EnterReturnsTrue) &&
                        divisor != bf_temporal_motion_divisor && std::isfinite(divisor) && divisor >= 0 &&
                        (divisor == 0 || std::isfinite((1.f / 60.f) / divisor))) {
                        bf_temporal_motion_divisor = divisor;
                        reset_plan();
                    }
                    ImGui::BeginDisabled(bf_temporal_motion_divisor == 0);
                    float shutter = bf_motion_shutter;
                    ImGui::SetNextItemWidth(128.F * scale);
                    if (ImGui::InputFloat(text("ui.RenderViewport.bf_motion_shutter").c_str(),
                            &shutter,
                            0,
                            0,
                            "%.9g",
                            ImGuiInputTextFlags_EnterReturnsTrue) &&
                        std::isfinite(shutter) && shutter >= 0 && shutter != bf_motion_shutter) {
                        bf_motion_shutter = shutter;
                        reset_plan();
                    }
                    if (ImGui::TreeNode(text("ui.RenderViewport.bf_dof").c_str())) {
                        ImGui::SetNextItemWidth(186.F * scale);
                        ImGui::InputFloat2(text("ui.RenderViewport.bf_dof_near").c_str(), focus_edit.data(), "%.6g");
                        ImGui::SetNextItemWidth(186.F * scale);
                        ImGui::InputFloat2(text("ui.RenderViewport.bf_dof_far").c_str(), focus_edit.data() + 2, "%.6g");
                        ImGui::SetNextItemWidth(128.F * scale);
                        ImGui::InputFloat(
                            text("ui.RenderViewport.bf_dof_radius").c_str(), &focus_edit[4], 0, 0, "%.6g");
                        const bool valid = preview::valid_bf_circular_dof(focus_edit);
                        if (!valid) {
                            ImGui::TextDisabled("%s", text("ui.RenderViewport.bf_dof_order").c_str());
                        }
                        ImGui::BeginDisabled(!valid || applied_focus == focus_edit);
                        if (ImGui::Button(text("ui.RenderViewport.bf_dof_apply").c_str())) {
                            applied_focus = focus_edit;
                            reset_plan();
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        ImGui::BeginDisabled(!applied_focus);
                        if (ImGui::Button(text("ui.RenderViewport.bf_dof_off").c_str())) {
                            applied_focus.reset();
                            reset_plan();
                        }
                        ImGui::EndDisabled();
                        ImGui::TreePop();
                    }
                    ImGui::EndDisabled();
                    ImGui::EndDisabled();
                }
                if (render_options &&
                    ImGui::MenuItem(
                        text("ui.Workspace.offline_render").c_str(), nullptr, false, static_cast<bool>(shown))) {
                    render_options();
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (ui::tool_button("##overlay", ui::Icon::layers, text("ui.RenderViewport.overlays").c_str())) {
                ImGui::OpenPopup("##view-overlays");
            }
            if (ImGui::BeginPopup("##view-overlays")) {
                auto flags = display_flags;
                const auto check = [&](std::string_view label, std::uint32_t flag, ImU32 color) {
                    if (ImGui::MenuItem(("    " + text(label)).c_str(), nullptr, (flags & flag) != 0)) {
                        flags ^= flag;
                        collision_only = false;
                    }
                    const auto pos = ImGui::GetItemRectMin();
                    ImGui::GetWindowDrawList()->AddCircleFilled(
                        {pos.x + 8.F * scale, pos.y + ImGui::GetItemRectSize().y * .5F}, 3.5F * scale, color);
                };
                check("ui.RenderViewport.geometry_normals", render::display_normals, IM_COL32(45, 203, 242, 255));
                ImGui::SetItemTooltip("%s", text("ui.RenderViewport.normal_overlay_hint").c_str());
                check("ui.MediaPane.tangent_arrows_magenta", render::display_tangents, IM_COL32(226, 45, 185, 255));
                if (!scene.skeleton.joints.empty()) {
                    check("ui.RenderViewport.skeleton_orange", render::display_skeleton, IM_COL32(255, 146, 42, 255));
                }
                if (!scene.skeleton.joints.empty() && (flags & render::display_skeleton)) {
                    ImGui::SetNextItemWidth(125.F * scale);
                    auto percent = bone_opacity * 100.F;
                    if (ImGui::SliderFloat(text("ui.RenderViewport.opacity").c_str(),
                            &percent,
                            0.F,
                            100.F,
                            "%.0f%%",
                            ImGuiSliderFlags_AlwaysClamp)) {
                        bone_opacity = percent / 100.F;
                        ++view_revision;
                    }
                }
                const bool drawable = scene.collision && !scene.collision->vertices.empty();
                const bool aligned = drawable && scene.collision->source->model_from_physics.has_value();
                if (ImGui::MenuItem(text("ui.Collision.overlay").c_str(),
                        nullptr,
                        !collision_only && (flags & render::display_collision),
                        aligned)) {
                    flags ^= render::display_collision;
                    collision_only = false;
                }
                if (drawable && !aligned && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    ImGui::SetTooltip("%s", text("ui.Collision.unaligned").c_str());
                }
                if (ImGui::MenuItem(text("ui.Collision.only").c_str(), nullptr, collision_only, drawable)) {
                    collision_only = !collision_only;
                    flags &= ~render::display_collision;
                    ++view_revision;
                }
                set_display(surface_mode, flags);
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (ui::tool_button("##frame", ui::Icon::frame, text("ui.RenderViewport.fit_view_f").c_str())) {
                frame_view();
            }
            ImGui::EndGroup();
            hovered |= ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            if (scene.effects && scene.effects->preview_bounds) {
                ImGui::SetCursorScreenPos(
                    {origin.x + 6.F * scale, origin.y + area.y - ImGui::GetFrameHeight() - 10.F * scale});
                ImGui::BeginGroup();
                draw_effect_controls();
                ImGui::EndGroup();
                hovered |=
                    ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) || ImGui::IsItemActive();
            }
            if (area.x > tool_width + 84.F * scale && area.y > 108.0F * scale) {
                const ImVec2 gizmo{origin.x + area.x - 40.0F * scale, origin.y + 39.0F * scale};
                hovered |= ImGui::IsMouseHoveringRect({gizmo.x - 35.0F * scale, gizmo.y - 35.0F * scale},
                    {gizmo.x + 35.0F * scale, gizmo.y + 35.0F * scale});
                draw_axes(gizmo, scale, camera_basis(area.x / area.y));
            }
        }
        ImGui::PopStyleColor(18);
        return hovered;
    }

    void SceneView::draw(const std::function<void()> &render_options,
        std::string_view empty_message,
        const ui::ViewportFeedback *feedback) {
        last_draw_frame = ImGui::GetFrameCount();
        const auto available = ImGui::GetContentRegionAvail();
        if (available.x < 8 || available.y < 8) {
            stop_navigation();
            return;
        }
        const auto origin = ImGui::GetCursorScreenPos();
        auto &draw = *ImGui::GetWindowDrawList();
        const ImVec2 limit{origin.x + available.x, origin.y + available.y};
        draw.AddRectFilled(origin, limit, ImGui::GetColorU32(ui::viewport_background));
        if (!document || !document->geometry.scene) {
            if (feedback) {
                ui::viewport_feedback(origin, available, *feedback);
            } else if (!empty_message.empty()) {
                draw.AddText(nullptr,
                    0.0F,
                    {origin.x + 12.0F, origin.y + 12.0F},
                    ImGui::GetColorU32(ui::viewport_foreground),
                    empty_message.data(),
                    empty_message.data() + empty_message.size(),
                    available.x - 24.0F);
            }
            ImGui::SetCursorScreenPos(origin);
            ImGui::Dummy(available);
            return;
        }
        const auto *viewport = ImGui::GetWindowViewport();
        const auto window_slot = services.desktop.next_frame_slot(viewport->ID);
        const auto density = viewport->FramebufferScale;
        const VkExtent2D extent{static_cast<std::uint32_t>(std::max(1.0F, available.x * density.x)),
            static_cast<std::uint32_t>(std::max(1.0F, available.y * density.y))};
        remember_displayable_frame();
        poll_environment();
        update_preparation();
        if (pending_input && !failure.code.empty()) {
            candidate_failure = std::exchange(failure, {});
            preparation.cancel();
            progress.reset();
            retire_candidate();
            validating = false;
            pending_input.reset();
            requested = {};
        }
        if (overview_released) {
            requested = extent;
        }
        if (window_slot && !environment_task.valid() && !preparation.pending() && !candidate && failure.code.empty() &&
            (requested.width != extent.width || requested.height != extent.height)) {
            prepare(extent, camera(extent));
        }
        if (window_slot && candidate && !candidate->scene->execution().ready()) {
            services.desktop.record_before_ui(viewport->ID,
                [candidate = candidate](VkCommandBuffer commands,
                    std::uint32_t slot,
                    const std::shared_ptr<const WindowPresentation::FrameCompletion> &completion) {
                if (candidate->upload && !candidate->upload->retired()) {
                    return;
                }
                candidate->scene->execution().record_uploads(commands, slot, candidate->failure);
                candidate->upload = completion;
            });
        }
        auto displayed = displayed_frame;
        // 视口保留可用输出槽，另一个槽用于生成新图像。
        const auto render_slot =
            displayed.owner && displayed.owner == shown ? 1 - displayed.slot : window_slot.value_or(0);
        auto *buffer = window_slot && shown ? &shown->slots[render_slot] : nullptr;
        const bool available_slot = buffer && (!buffer->rendering || buffer->rendering->retired());
        if (available_slot) {
            if (!buffer->texture) {
                const vulkan::Image *image = nullptr;
                if (shown->scene->execution().output(render_slot, image, failure)) {
                    buffer->texture =
                        ImGui_ImplVulkan_AddTexture(image->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                }
            }
        }
        if (displayed.owner) {
            const auto texture = displayed.owner->slots[displayed.slot].texture;
            auto &selection = displayed.owner->composite_texture;
            selection.SetTexID(reinterpret_cast<std::uintptr_t>(texture));
            draw.AddImage(selection.GetTexRef(), origin, limit);
        }
        if (feedback) {
            ui::viewport_feedback(origin, available, *feedback);
        } else if (!error().code.empty()) {
            ui::viewport_feedback(origin, available, {.phase = localization::render(error().message, language)});
        } else if (const auto label = load_stage_label(load_stage()); !label.empty()) {
            ui::viewport_feedback(origin, available, {.phase = localization::translate(label, language), .busy = true});
        }
        const auto controls_hovered = draw_controls(origin, available, render_options);
        navigate(origin, available, controls_hovered);
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(available);
        const auto &scene = *document->geometry.scene;
        const bool record = available_slot && buffer->texture &&
            current_renderer() == scene.pipeline->resolve_renderer(scene, renderer);
        if (!record && !displayed.owner) {
            return;
        }
        const auto frame = record ? camera(extent) : render::FrameSnapshot{};
        const Frame fact{record ? ++frame_number : 0,
            document->snapshot ? document->snapshot->read_generation : 0,
            view_revision,
            viewport->ID,
            true};
        services.desktop.record_before_ui(viewport->ID,
            // 即使本轮只合成旧画面，窗口提交也必须持有其资源直至 fence 退休。
            [view = record ? shown : nullptr,
                displayed = std::move(displayed),
                frame,
                pose = pose,
                states = mesh_states,
                fact,
                render_slot](VkCommandBuffer commands,
                std::uint32_t,
                const std::shared_ptr<const WindowPresentation::FrameCompletion> &completion) {
            auto *sampled = displayed.owner ? &displayed.owner->slots[displayed.slot] : nullptr;
            if (view) {
                auto &target = view->slots[render_slot];
                render::PassStatistics statistics;
                auto snapshot = frame;
                // UI 可在 GPU 忙时仅构建界面，不进入本回调。不能用 UI 帧号判断场景连续性。
                snapshot.continuity->frame = view->recording_index++;
                snapshot.pose = pose.get();
                if (states) {
                    snapshot.states = *states;
                }
                target.frame = {};
                target.composition.reset();
                view->failure = {};
                if (view->scene->record(commands, render_slot, snapshot, statistics, view->failure)) {
                    completion->on_submit([scene = view->scene, render_slot] {
                        scene->submitted(render_slot);
                    });
                    target.frame = fact;
                    target.frame.visible_by_lod = std::move(statistics.visible_by_lod);
                    target.frame.particles = view->scene->observations().particles;
                    target.frame.particle_focus = view->scene->observations().particle_focus;
                    target.frame.particle_time = snapshot.effect_time_seconds;
                    target.frame.recorded_display = std::move(statistics.recorded_display);
                    target.frame.draw_calls = statistics.draw_calls;
                    target.frame.triangles = statistics.triangles;
                    target.frame.compute_dispatches = statistics.compute_dispatches;
                    if (displayed.owner == view) {
                        view->composite_texture.SetTexID(reinterpret_cast<std::uintptr_t>(target.texture));
                        sampled = &target;
                    }
                }
                target.rendering = completion;
            }
            if (!sampled) {
                return;
            }
            if (sampled->frame.viewport != fact.viewport) {
                sampled->frame.viewport = fact.viewport;
                sampled->frame.complete = false;
                sampled->composition = completion;
            } else if (!sampled->composition ||
                (sampled->composition->retired() && !sampled->composition->presented())) {
                sampled->frame.complete |= static_cast<bool>(sampled->composition);
                sampled->composition = completion;
            }
        });
    }
}
