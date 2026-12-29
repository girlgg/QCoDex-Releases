#include <qcodex/preview/prepared_scene.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <algorithm>
#include <atomic>

namespace qcodex::preview {
    using namespace materials;
    namespace {
        std::atomic<std::uint64_t> live_prepared_scenes = 0;

    }
    PreparedScene::PreparedScene() {
        ++live_prepared_scenes;
    }
    PreparedScene::~PreparedScene() {
        --live_prepared_scenes;
    }
    std::uint64_t PreparedScene::live_instances() {
        return live_prepared_scenes.load();
    }
    bool PreparedScene::open(OpenRequest request,
        jobs::Executor &executor,
        std::shared_ptr<PreparedScene> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        auto value = std::shared_ptr<PreparedScene>(new PreparedScene());
        if (!value->initialize(std::move(request), executor, failure, cancel)) {
            return false;
        }
        output = std::move(value);
        return true;
    }
    bool PreparedScene::initialize(OpenRequest request,
        jobs::Executor &jobs,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::optional<pipeline::ScenePlan> prepared) {
        auto &[context, geometry, images, frame, frame_slots, staging, previous, progress] = request;
        if (!context || !geometry || !geometry->pipeline || !images || !frame_slots) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "A material scene needs geometry, images and frame slots"};
            return false;
        }
        scene_geometry = geometry;
        display = frame.material_display;
        prepared_weather_row = frame.map_weather_row;
        if (previous && previous->scene_geometry->pipeline != geometry->pipeline) {
            previous.reset();
        }
        frame.ray_capable = context->info().rays.ray_query;
        selected_renderer = geometry->pipeline->resolve_renderer(*geometry, frame.renderer);
        const bool shared_scene =
            frame.share_scene_resources_only || (previous && previous->selected_renderer != selected_renderer);
        qcodex::pipeline::ScenePlan plan;
        if (prepared) {
            plan = std::move(*prepared);
        } else if (!scene_geometry->pipeline->plan_scene(scene_geometry,
                       *images,
                       std::move(frame),
                       "scene-view",
                       plan,
                       operation_failure,
                       cancel,
                       previous ? previous->recipe : nullptr)) {
            return false;
        }
        updates = std::move(plan.updates);
        if (!updates) {
            operation_failure = {"invalid_render_input", "Missing prepared pipeline view"};
            return false;
        }
        preparation_stats.plan_ms = plan.cpu_plan_ms;
        preparation_stats.shader_wait_ms = plan.shader_wait_ms;
        material_issues = std::move(plan.material_issues);
        recipe = std::move(plan.geometry);
        raw_outputs = std::move(plan.raw_outputs);
        source_buffers = std::move(plan.source_buffers);
        auto view = std::move(plan.execution);
        view.passes.progress = std::move(progress);
        render::Renderer::OpenRequest render_request{std::move(context),
            std::move(plan.render_scene),
            std::move(view),
            frame_slots,
            std::move(staging),
            !shared_scene && previous ? previous->renderer : nullptr,
            shared_scene && previous ? previous->renderer : nullptr};
        if (!render::Renderer::open(std::move(render_request), jobs, renderer, operation_failure, cancel)) {
            return false;
        }
        const auto stats = renderer->preparation_statistics();
        preparation_stats.shaders_ms = stats.shaders_ms;
        preparation_stats.resources_ms = stats.resources_ms;
        preparation_stats.passes_ms = stats.passes_ms;
        return true;
    }
    jobs::Work<std::shared_ptr<PreparedScene>> PreparedScene::prepare_async(
        OpenRequest request, jobs::Executor &executor, std::stop_token stop) {
        auto &[context, geometry, images, frame, frame_slots, staging, previous, progress] = request;
        if (!context || !geometry || !geometry->pipeline || !images || !frame_slots) {
            co_return diagnostics::Failure{
                "invalid_render_input", "Background scene needs device, geometry, images and slots"};
        }
        if (previous && previous->scene_geometry->pipeline != geometry->pipeline) {
            previous.reset();
        }
        frame.ray_capable = context->info().rays.ray_query;
        auto plan = co_await geometry->pipeline->prepare_scene_async(
            geometry, images, frame, "scene-view", stop, previous ? previous->recipe : nullptr);
        if (!plan) {
            co_return plan.error();
        }
        auto result = std::shared_ptr<PreparedScene>(new PreparedScene());
        diagnostics::Failure failure;
        if (!result->initialize(std::move(request), executor, failure, stop, std::move(plan).value())) {
            co_return failure;
        }
        co_return result;
    }
    bool PreparedScene::matches_weather_resources(std::optional<std::uint32_t> row) const {
        return prepared_weather_row == row ||
            (!scene_geometry->effects &&
                scene_geometry->classified_weather_for_row(prepared_weather_row) ==
                    scene_geometry->classified_weather_for_row(row) &&
                scene_geometry->weather_regions_for_row(prepared_weather_row) ==
                    scene_geometry->weather_regions_for_row(row));
    }
    bool PreparedScene::begin_output_capture(std::uint32_t slot,
        std::unique_ptr<render::OutputReadback> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!raw_outputs) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "No raw capture plan for this material scene"};
            return false;
        }
        return renderer->begin_output_capture(
            slot, raw_outputs->resources, raw_outputs->max_bytes, operation_output, operation_failure);
    }
    bool PreparedScene::record(VkCommandBuffer commands,
        std::uint32_t slot,
        const render::FrameSnapshot &snapshot,
        render::PassStatistics &operation_output,
        diagnostics::Failure &operation_failure) {
        render::PassStatistics stats;
        const auto execution_snapshot = updates->select(snapshot);
        if (!renderer->record(commands, slot, execution_snapshot, *updates, stats, operation_failure)) {
            return false;
        }
        stats.water_sun_history_updates_remaining = updates->water_updates_remaining;
        if (!this->raw_outputs) {
            operation_output = std::move(stats);
            return true;
        }
        const auto *recorded = renderer->recorded_visibility();
        if (!recorded) {
            operation_failure = diagnostics::Failure{"invalid_render_input", "No recorded visibility for raw capture"};
            return false;
        }
        const auto &visible = *recorded;
        if (snapshot.mode != render::SurfaceMode::lit ||
            (!this->raw_outputs->owners.empty() &&
                !std::ranges::any_of(this->raw_outputs->owner_meshes, [&](auto mesh) {
            return mesh < visible.ranges.size() && visible.active.at(mesh) && !visible.ranges[mesh].empty();
        }))) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                localization::message(
                    "message.material-viewport.raw_owner_has_no_actual_visible_indexed_lit_draw_this_frame")};
            return false;
        }
        if (this->raw_outputs) {
            auto &capture = *this->raw_outputs;
            capture.visible_meshes.clear();
            for (std::size_t n = 0; n < scene_geometry->meshes.size(); ++n) {
                if (n < visible.ranges.size() && visible.active.at(n) && !visible.ranges[n].empty() &&
                    n < capture.mesh_materials.size() && capture.mesh_materials[n]) {
                    const auto &mesh = scene_geometry->meshes[n];
                    if (mesh.vertices.empty() || mesh.indices.empty()) {
                        continue;
                    }
                    capture.visible_meshes.push_back({std::uint32_t(n),
                        mesh.mesh,
                        *capture.mesh_materials[n],
                        mesh.vertices.size(),
                        mesh.indices.size(),
                        visible.ranges[n]});
                }
            }
            capture.recorded_slot = slot;
            capture.recorded_frame = renderer->recorded_frame();
            if (const auto *camera = renderer->recorded_camera_composition_frame()) {
                capture.recorded_camera_composition_frame = *camera;
            }
            capture.recorded_lights = snapshot.lighting.lights;
        }
        operation_output = std::move(stats);
        return true;
    }

} // namespace qcodex::preview
