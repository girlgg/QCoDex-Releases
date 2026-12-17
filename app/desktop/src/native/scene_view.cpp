#include "scene_view.hpp"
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
        std::array<Slot, 2> slots;
        /// @brief ImGui 录制时读取描述符，场景录制成功后才切换到新图像。
        ImTextureData composite_texture;
        std::shared_ptr<const WindowPresentation::FrameCompletion> upload;
        diagnostics::Failure failure;
    };

    SceneView::SceneView(Services services, std::string language)
        : services(std::move(services)), language(std::move(language)), preparation(this->services.jobs),
          environment_jobs(this->services.jobs, jobs::Lane::io) {}

    SceneView::~SceneView() {
        stop_navigation();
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
        stop_navigation();
        ++view_revision;
        pending_input.reset();
        candidate_failure = {};
        this->document = std::move(document);
        pose.reset();
        mesh_states.reset();
        candidate.reset();
        shown.reset();
        validating = false;
        first_frame_ready = false;
        requested = {};
        failure = {};
        center = {};
        radius = 1.0F;
        if (!same_document) {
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
        const auto &geometry = *this->document->geometry.geometry;
        if (geometry.bounds) {
            const auto &[low, high] = *geometry.bounds;
            for (std::size_t axis = 0; axis < center.size(); ++axis) {
                center[axis] = (low[axis] + high[axis]) * 0.5F;
            }
            radius = std::max(0.001F, 0.5F * std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]));
        }
        preview::prepare_lighting(lighting_options.rigs[lighting_options.preset],
            this->document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y,
            lighting,
            failure);
    }

    void SceneView::stage_input(std::shared_ptr<const preview::RenderInput> next) {
        if (pending_input == next ||
            (next &&
                (!document || next->snapshot != document->snapshot ||
                    (next->geometry.scene != document->geometry.scene &&
                        next->geometry.scene->pipeline == document->geometry.scene->pipeline)))) {
            return;
        }
        preparation.cancel();
        candidate.reset();
        validating = false;
        candidate_failure = {};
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

    bool SceneView::set_camera(std::optional<float> yaw, std::optional<float> pitch, std::optional<float> zoom) {
        if ((yaw && !std::isfinite(*yaw)) || (pitch && (!std::isfinite(*pitch) || std::abs(*pitch) > 1.5F)) ||
            (zoom && (!std::isfinite(*zoom) || *zoom < 0.1F || *zoom > 15.0F))) {
            return false;
        }
        if ((yaw && angle != *yaw) || (pitch && elevation != *pitch) || (zoom && distance_scale != *zoom)) {
            if (yaw || pitch) {
                camera_axis = -1;
            }
            angle = yaw.value_or(angle);
            elevation = pitch.value_or(elevation);
            distance_scale = zoom.value_or(distance_scale);
            ++view_revision;
        }
        return true;
    }

    SceneView::Frame SceneView::frame_state() const {
        Frame state;
        state.generation = document && document->snapshot ? document->snapshot->read_generation : 0;
        state.revision = view_revision;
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
        return candidate ? LoadStage::uploading : LoadStage::preparing;
    }

    std::string_view SceneView::load_stage_label(LoadStage stage) {
        switch (stage) {
        case LoadStage::preparing:
            return "ui.PreviewTab.loading_scene";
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

    void SceneView::set_lighting(const preview::LightingOptions &options) {
        if (!preview::validate_lighting(options, environment_failure)) {
            return;
        }
        lighting_options = options;
        if (options.rigs[options.preset].environment && !environment.environment && !environment_task.valid()) {
            start_environment({});
        }
        if (document && document->geometry.scene) {
            preview::prepare_lighting(options.rigs[options.preset],
                document->geometry.scene->source_up_axis == asset::SourceUpAxis::positive_y,
                lighting,
                failure);
            ++view_revision;
        }
    }

    void SceneView::set_display(render::SurfaceMode mode, std::uint32_t flags) {
        if (mode == render::SurfaceMode::wire && !wire_available()) {
            return;
        }
        if (surface_mode != mode || display_flags != flags) {
            surface_mode = mode;
            display_flags = flags;
            ++view_revision;
        }
    }

    bool SceneView::freeze_render(VkExtent2D extent, preview::RenderInput &result, diagnostics::Failure &error) const {
        if (!document || !shown || !extent.width || !extent.height) {
            error = {"missing_view", "Wait until the requested scene is ready before rendering"};
            return false;
        }
        const auto view = camera(extent);
        auto frozen = *document;
        frozen.camera = preview::RenderCamera{view.view_projection, view.inverse, view.eye};
        frozen.lighting = view.lighting;
        frozen.environment = environment;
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
        const float distance = render::camera_frame_distance(aspect, radius, 0.01F) * distance_scale;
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
        const auto clip = render::camera_clipping({}, source.display_units_per_meter(), frame.eye, center, radius)
                              .value_or(render::CameraClipping{radius * 0.001F, basis.distance + 2.0F * radius});
        auto projection = render::preview_projection(aspect, clip);
        if (camera_axis >= 0) {
            const float half_height = basis.distance * std::tan(std::numbers::pi_v<float> / 8.0F);
            projection = {};
            projection[0] = 1.0F / (half_height * aspect);
            projection[5] = 1.0F / half_height;
            projection[10] = 1.0F / (clip.far_plane - clip.near_plane);
            projection[14] = clip.far_plane * projection[10];
            projection[15] = 1.0F;
        }
        frame.view_projection = render::multiply(projection, render::look_at(frame.eye, basis.target, basis.up));
        frame.inverse = render::inverse(frame.view_projection).value_or(render::identity_matrix);
        frame.lighting = lighting;
        if (source.map_scene && source.pipeline->kind() == pipeline::Kind::ff) {
            frame.lighting.count = 0;
            source.apply_map_directional_light(source.map_environment_row(frame.eye), frame.lighting);
        }
        frame.pose = pose.get();
        frame.continuity = {static_cast<std::uint32_t>(ImGui::GetFrameCount()), camera_axis};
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
        view.environment = environment.environment;
        view.device_programs = services.programs;
        view.extent = extent;
        view.values.view_projection = frame.view_projection;
        view.values.inverse_view_projection = frame.inverse;
        view.values.camera_exposure = {frame.eye[0], frame.eye[1], frame.eye[2], frame.lighting.exposure};
        view.values.light_count[1] = 1;
        view.lights.assign(frame.lighting.lights.begin(), frame.lighting.lights.begin() + frame.lighting.count);
        const auto &input = pending_input ? pending_input : document;
        view.screen_occlusion = input->geometry.scene->pipeline->kind() == pipeline::Kind::ff;
        preparation.begin({services.context,
            input->geometry.scene,
            input->geometry.images,
            std::move(view),
            2,
            services.staging,
            shown && input->geometry.scene == document->geometry.scene ? shown->scene : nullptr});
        requested = extent;
    }

    void SceneView::update_preparation() {
        first_frame_ready |= load_stage() == LoadStage::ready;
        std::optional<preview::ScenePreparation::Result> result;
        if (!preparation.collect(result, failure)) {
            candidate.reset();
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
            candidate.reset();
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
            candidate.reset();
            validating = false;
            return;
        }
        if (verified) {
            candidate->scene->execution().publish_shared_resources();
            if (pending_input) {
                if (document->geometry.scene == pending_input->geometry.scene) {
                    ++view_revision;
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
                displayed_frame = {shown, index, slot.frame.number};
            }
        }
    }

    void SceneView::frame_view() {
        offset = {};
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
            frame_view();
        }
        if (io.MouseWheel != 0.0F) {
            if (drag_button == ImGuiMouseButton_Right) {
                movement_speed = std::clamp(movement_speed * std::exp(io.MouseWheel * 0.23F), 0.03125F, 32.0F);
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
            const float units_per_pixel = 2.0F * basis.distance * std::tan(std::numbers::pi_v<float> / 8.0F) / area.y;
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
            const float speed = radius * movement_speed * std::min(io.DeltaTime, 0.05F) / length;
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

    void SceneView::start_environment(std::optional<std::filesystem::path> path) {
        environment_task.cancel();
        environment_failure = {};
        environment_task = environment_jobs.launch("desktop.load-environment",
            [path = std::move(path), memory = services.jobs.memory_budget()](
                jobs::TaskContext &task) -> tasks::Result<render::EnvironmentInput> {
            diagnostics::Failure failure;
            render::EnvironmentInput input;
            if (!render::load_environment(path, memory, input, failure, task.stop_token())) {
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
                    start_environment(std::move(path));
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
        environment = std::move(result).value();
        preparation.cancel();
        candidate.reset();
        validating = false;
        requested = {};
        ++view_revision;
    }

    void SceneView::draw_lighting() {
        const auto text = [this](std::string_view id) {
            return localization::translate(id, language);
        };
        auto options = lighting_options;
        constexpr std::array presets{"light.sun",
            "light.studio",
            "light.softbox",
            "light.rim_preset",
            "light.outdoor",
            "light.neutral",
            "light.hdri"};
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12);
        if (ImGui::BeginCombo("##preset", text(presets[options.preset]).c_str())) {
            for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
                if (ImGui::Selectable(text(presets[i]).c_str(), i == options.preset)) {
                    options.preset = i;
                    light_index = 0;
                }
            }
            ImGui::EndCombo();
        }
        auto &rig = options.rigs[options.preset];
        ImGui::SameLine();
        if (ImGui::Button(text("ui.LightingPane.reset").c_str())) {
            rig = preview::default_lighting().rigs[options.preset];
            light_index = 0;
        }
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
            ImGui::SameLine();
            ImGui::BeginDisabled(!rig.environment);
            ImGui::Checkbox(text("ui.LightingPane.show_background").c_str(), &rig.background);
            ImGui::EndDisabled();
            ImGui::BeginDisabled(environment_dialog || environment_task.valid());
            if (ImGui::Button(text("ui.LightingPane.select_hdr").c_str())) {
                environment_dialog = FolderDialog::open_hdr();
            }
            if (ImGui::Button(text("ui.LightingPane.restore_built_in_environment").c_str())) {
                start_environment({});
            }
            ImGui::EndDisabled();
            slider("ui.LightingPane.rotation", rig.angle, -180, 180);
            slider("ui.LightingPane.brightness", rig.strength, 0, 10);
        }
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

    bool SceneView::draw_controls(
        ImVec2 origin, ImVec2 area, const std::function<void()> &render_options, PipelineMenu *menu) {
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
            const float fixed_width = 4 * tool_height + 3 * gap + scale;
            const auto label = [](pipeline::Kind kind) {
                return kind == pipeline::Kind::ff ? "FF" : "QCoDex";
            };
            const auto active = current_pipeline();
            const auto pipeline_label = std::string(label(active)) + "###pipeline";
            auto mode_label = text(modes[static_cast<std::size_t>(surface_mode)]) + "###surface";
            const float full_width =
                fixed_width + ui::toolbar_button_width(mode_label.c_str()) + gap + ui::toolbar_button_width("QCoDex");
            const bool separate = menu && area.x >= full_width + 84.F * scale;
            if (menu && !separate) {
                const auto combined = std::string(label(active)) + " · " + mode_label;
                if (fixed_width + ui::toolbar_button_width(combined.c_str()) + 12.F * scale <= area.x) {
                    mode_label = combined;
                }
            }
            const float tool_width = fixed_width + ui::toolbar_button_width(mode_label.c_str()) +
                (separate ? gap + ui::toolbar_button_width(pipeline_label.c_str()) : 0.F);
            const auto pipeline_items = [&] {
                ImGui::TextDisabled("%s", text("ui.PreviewTab.pipeline").c_str());
                for (const auto kind : {pipeline::Kind::qcodex, pipeline::Kind::ff}) {
                    const bool blocked = kind == pipeline::Kind::ff && surface_mode == render::SurfaceMode::wire;
                    if (ImGui::MenuItem(label(kind), nullptr, kind == active, !blocked)) {
                        menu->selection = kind;
                    }
                    if (blocked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        ImGui::SetTooltip("%s", text("ui.PreviewTab.pipeline_wire").c_str());
                    }
                }
            };
            ImGui::GetWindowDrawList()->AddRectFilled(tools_origin,
                {tools_origin.x + tool_width, tools_origin.y + tool_height},
                IM_COL32(25, 34, 48, 225),
                5.F * scale);
            ImGui::BeginGroup();
            if (separate) {
                if (ui::toolbar_button(ui::Icon::assembly, pipeline_label.c_str(), false)) {
                    ImGui::OpenPopup("##pipelines");
                }
                ImGui::SetItemTooltip("%s", text("ui.PreviewTab.pipeline").c_str());
                ImGui::SetNextWindowPos(
                    {ImGui::GetItemRectMin().x, tools_origin.y + tool_height + 4.F * scale}, ImGuiCond_Appearing);
                if (ImGui::BeginPopup("##pipelines")) {
                    pipeline_items();
                    ImGui::EndPopup();
                }
                ImGui::SameLine();
            }
            if (ui::toolbar_button(ui::Icon::display_mode, mode_label.c_str(), false)) {
                ImGui::OpenPopup("##surface-modes");
            }
            ImGui::SetNextWindowPos(
                {ImGui::GetItemRectMin().x, tools_origin.y + tool_height + 4.F * scale}, ImGuiCond_Appearing);
            if (ImGui::BeginPopup("##surface-modes")) {
                if (menu && !separate) {
                    pipeline_items();
                    ImGui::Separator();
                }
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
            ImGui::SetNextWindowPos({tools_origin.x, tools_origin.y + tool_height + 4.F * scale}, ImGuiCond_Appearing);
            ImGui::SetNextWindowSizeConstraints(
                {320.F * scale, 0}, {420.F * scale, std::max(160.F * scale, area.y - 55.F * scale)});
            if (ImGui::BeginPopup("##lights")) {
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{7.F * scale, 5.F * scale});
                draw_lighting();
                ImGui::PopStyleVar();
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            if (ui::tool_button("##render-options", ui::Icon::camera, text("ui.PreviewTab.render").c_str())) {
                ImGui::OpenPopup("##view-render-menu");
            }
            if (ImGui::BeginPopup("##view-render-menu")) {
                auto options = lighting_options;
                auto &rig = options.rigs[options.preset];
                ImGui::SetNextItemWidth(160.F * scale);
                bool changed =
                    ImGui::SliderFloat("##exposure", &rig.exposure, -8.F, 8.F, "", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    rig.exposure = preview::default_lighting().rigs[options.preset].exposure;
                    changed = true;
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(72.F * scale);
                changed |= ImGui::DragFloat(text("ui.LightingPane.exposure").c_str(),
                    &rig.exposure,
                    .05F,
                    -8.F,
                    8.F,
                    "%.2f EV",
                    ImGuiSliderFlags_AlwaysClamp);
                if (changed) {
                    set_lighting(options);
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
                const auto &scene = *document->geometry.scene;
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
            if (menu && !menu->status.empty() && area.x > 40.F * scale) {
                const auto &status = menu->status;
                const float pad = 6.F * scale;
                const float wrap = area.x - 4 * pad;
                const auto size = ImGui::CalcTextSize(status.c_str(), nullptr, false, wrap);
                const float bottom = origin.y + area.y - pad;
                const float top = std::max(tools_origin.y + tool_height + pad, bottom - size.y - 2 * pad);
                if (bottom > top + 2 * pad) {
                    auto &draw = *ImGui::GetWindowDrawList();
                    const ImVec2 start{origin.x + pad, top};
                    const ImVec2 end{start.x + size.x + 2 * pad, bottom};
                    draw.AddRectFilled(start, end, IM_COL32(25, 34, 48, 235), 4.F * scale);
                    draw.PushClipRect(start, end, true);
                    draw.AddText(nullptr,
                        0.F,
                        {start.x + pad, top + pad},
                        ImGui::GetColorU32(ImGuiCol_Text),
                        status.c_str(),
                        nullptr,
                        wrap);
                    draw.PopClipRect();
                    if (ImGui::IsMouseHoveringRect(start, end)) {
                        ImGui::SetTooltip("%s", status.c_str());
                    }
                }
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
        const ui::ViewportFeedback *feedback,
        PipelineMenu *menu) {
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
            candidate.reset();
            validating = false;
            pending_input.reset();
            requested = {};
        }
        if (window_slot && !preparation.pending() && !candidate && failure.code.empty() &&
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
        const bool record = available_slot && buffer->texture;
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
        const auto controls_hovered = draw_controls(origin, available, render_options, menu);
        navigate(origin, available, controls_hovered);
        ImGui::SetCursorScreenPos(origin);
        ImGui::Dummy(available);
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
                    target.frame.recorded_display = std::move(statistics.recorded_display);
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
