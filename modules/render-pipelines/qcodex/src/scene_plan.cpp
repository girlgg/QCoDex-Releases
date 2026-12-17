#include <qcodex/forward/irradiance.hpp>
#include "workbench.hpp"
#include <qcodex/forward/model_plan.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <set>

namespace qcodex::pipeline {
    using namespace materials;
    using namespace render;
    namespace {
        /** @brief 在单采样路径或延迟背景完成后执行真实四采样相机累积；不把光学层加入背景 TLAS 或伪造 D0。 */
        bool camera_composition_plan(const ViewConfiguration &source_frame,
            const std::string &camera_prefix,
            const std::string &background_prefix,
            bool stencil,
            const std::vector<SceneMaterial> &materials,
            const std::set<std::uint64_t> &camera_materials,
            const MaterialPassPlanner &background,
            PassPlan &output,
            std::vector<ProcessingGroup> &groups,
            std::map<std::uint64_t, std::vector<PassBinding>> &surface_bindings,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            ViewConfiguration camera = source_frame;
            camera.technique = Technique::forward;
            camera.samples = VK_SAMPLE_COUNT_4_BIT;
            std::array<std::uint32_t, 2> camera_grid{};
            if (!prepare_view_configuration(camera, camera_grid, failure)) {
                return false;
            }
            PassPlan plan;
            if (!append_camera_composition_resources(plan, camera, camera_prefix, camera_grid, stencil, failure)) {
                return false;
            }
            ProcessingContext context{camera_prefix,
                camera.extent,
                camera.samples,
                camera_prefix + "/depth",
                camera_prefix + "/hdr-msaa",
                camera_prefix + "/hdr",
                {{0, 0, camera_prefix + "/frame"},
                    {0, 1, background_prefix + "/joints"},
                    {0, 2, background_prefix + "/lights"},
                    {0,
                        3,
                        source_frame.environment ? background_prefix + "/environment-background"
                                                 : background_prefix + "/black"},
                    {0,
                        4,
                        source_frame.environment && !source_frame.environment->specular.empty()
                            ? background_prefix + "/environment-specular"
                            : source_frame.environment ? background_prefix + "/environment-background"
                                                       : background_prefix + "/black"},
                    {0, 5, background_prefix + "/environment-sampler"},
                    {0, 6, camera_prefix + "/scene"},
                    {0, 7, camera_prefix + "/scene-depth"},
                    {0, 8, camera_prefix + "/sample-depth"},
                    {0, 9, camera_prefix + "/sample-visibility"},
                    {0, 17, background_prefix + "/map-spot-lights"}},
                false};
            bind_map_baked_lighting(context.frame_bindings, background_prefix);
            bind_map_reflection(context.frame_bindings, background_prefix);
            bind_map_sky_irradiance(context.frame_bindings, background_prefix);
            bind_map_decals(context.frame_bindings, background_prefix);
            bind_map_wind(context.frame_bindings, nullptr, background_prefix);
            bind_projected_weather(context.frame_bindings, nullptr, background_prefix);
            bind_map_classified_weather(context.frame_bindings, nullptr, false, background_prefix);
            std::vector<SceneMaterial> selected;
            for (const auto &material : materials) {
                if (camera_materials.contains(material.id)) {
                    selected.push_back(material);
                }
            }
            std::unique_ptr<MaterialPassPlanner> planner;
            if (!MaterialPassPlanner::open(plan, context, std::move(selected), planner, failure, cancel)) {
                return false;
            }
            ViewPassRequest request{camera, camera_prefix, camera_grid, stencil, false, context.frame_bindings};
            for (auto &stage : view_pass_sequence(request, {})) {
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (auto *pass = std::get_if<RenderPass>(&stage)) {
                    if (pass->purpose != PassPurpose::display_composite) {
                        if (pass->purpose == PassPurpose::view_clear) {
                            pass->purpose = PassPurpose::general;
                        }
                        plan.passes.push_back(std::move(*pass));
                    }
                    continue;
                }
                switch (std::get<ViewContribution>(stage)) {
                case ViewContribution::inputs: {
                    if (!planner->append_inputs(failure)) {
                        return false;
                    }
                    break;
                }
                case ViewContribution::opaque: {
                    for (const auto &material : materials) {
                        const auto material_phase = phase(*material.instance);
                        if (camera_materials.contains(material.id) ||
                            (material_phase != 0 && material_phase != depth_only_phase)) {
                            continue;
                        }
                        const auto &execution = material.instance->program->execution;
                        for (const auto &mesh : material.meshes) {
                            if (cancel.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            if (!mesh.visible) {
                                continue;
                            }
                            PassGraphics pass;
                            pass.source = source(*material.instance);
                            pass.vertex = execution.vertex;
                            pass.fragment = material.instance->state.alpha == AlphaMode::cutout ||
                                    !material.instance->program->ray_coverage
                                ? execution.fragment
                                : "fs_path_depth";
                            pass.extent = camera.extent;
                            auto depth_state = mesh.vertex_layout;
                            depth_state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                            if (!graphics_state(*material.instance, std::move(depth_state), pass.state, failure)) {
                                return false;
                            }
                            pass.state.samples = camera.samples;
                            pass.state.sample_shading = execution.frequency == Frequency::sample;
                            pass.state.depth_format = stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
                            pass.state.stencil_format = stencil ? pass.state.depth_format : VK_FORMAT_UNDEFINED;
                            pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
                            for (auto &color : pass.state.colors) {
                                color.blend.colorWriteMask = 0;
                            }
                            if (const auto &depth_only = execution.depth_only) {
                                pass.state.depth_bias_constant = depth_only->bias_constant;
                                pass.state.depth_bias_slope = depth_only->bias_slope;
                            }
                            pass.colors = {
                                {camera_prefix + "/hdr-msaa", camera_prefix + "/hdr", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                                {camera_prefix + "/visibility", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                            pass.depth = PassDepth{camera_prefix + "/depth", VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                            pass.bindings = context.frame_bindings;
                            if (mesh.lightmap_coordinates) {
                                bind_lightmap_coordinates(pass.bindings, *mesh.lightmap_coordinates);
                            }
                            // 与普通不透明绘制一致：覆盖片元保留原丢弃，未启用的 scene 分支绑定有效空输入。
                            // 光学层的真实背景快照在 seed 之后产生，不由深度绘制读取。
                            for (auto &binding : pass.bindings) {
                                if (binding.group == 0 && binding.binding == 6) {
                                    binding.resource = background_prefix + "/black";
                                }
                            }
                            pass.bindings.insert(
                                pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
                            if (mesh.draw_uniform) {
                                pass.bindings.push_back({2, 0, *mesh.draw_uniform});
                            }
                            if (execution.mesh_source_buffer && mesh.source_buffer) {
                                pass.bindings.push_back({2, 2, *mesh.source_buffer});
                            }
                            std::vector<PassBinding> surface;
                            if (!background.surface_bindings(material.id, surface, failure)) {
                                return false;
                            }
                            pass.bindings.insert(pass.bindings.end(), surface.begin(), surface.end());
                            pass.draws = mesh.draws;
                            if (cancel.stop_requested()) {
                                failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            plan.passes.push_back({camera_prefix + "/opaque/" + std::to_string(material.id) + "/" +
                                    std::to_string(mesh.activity_key.value_or(0)),
                                std::move(pass),
                                {},
                                3});
                        }
                    }
                    break;
                }
                case ViewContribution::additive_groups: {
                    PassGraphics seed;
                    seed.source = {"camera_composition.hlsl",
                        std::make_shared<const std::string>(frame_shader_source(FrameShader::camera_composition))};
                    seed.vertex = "vs_camera_composition";
                    seed.fragment = "fs_camera_composition";
                    seed.extent = camera.extent;
                    seed.state.samples = camera.samples;
                    seed.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                    seed.colors = {
                        {camera_prefix + "/hdr-msaa", camera_prefix + "/hdr", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                    seed.bindings = {{3, 0, background_prefix + "/hdr"}};
                    seed.draws = {{}};
                    plan.passes.push_back({camera_prefix + "/seed-background", std::move(seed), {}, 3});
                    plan.passes.push_back({camera_prefix + "/snapshot",
                        PassImageCopy{camera_prefix + "/hdr", camera_prefix + "/scene"},
                        {},
                        3});
                    if (!planner->append_additive_groups(failure)) {
                        return false;
                    }
                    break;
                }
                default: {
                    break;
                }
                }
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            plan.passes.push_back(
                {camera_prefix + "/publish", PassImageCopy{camera_prefix + "/hdr", background_prefix + "/hdr"}, {}, 3});
            const std::vector<ProcessingGroup> *prepared_groups;
            if (!planner->groups(prepared_groups, failure)) {
                return false;
            }
            groups = *prepared_groups;
            for (const auto &material : materials) {
                if (camera_materials.contains(material.id) &&
                    !planner->surface_bindings(material.id, surface_bindings[material.id], failure)) {
                    return false;
                }
            }
            planner.reset();
            output = std::move(plan);
            return true;
        }
    } // namespace
    bool ray_technique_supported(
        const SceneGeometry &geometry, render::Technique technique, diagnostics::Failure &failure) {
        if (technique != render::Technique::path_tracing) {
            return true;
        }
        if (!geometry.diagnostic_material ||
            !materials::ray_material_supported(*geometry.diagnostic_material, true, failure)) {
            if (!geometry.diagnostic_material) {
                failure = {"ray_material_unavailable", "The diagnostic execution material is unavailable"};
            }
            return false;
        }
        if (!std::ranges::any_of(geometry.meshes, [](const auto &mesh) {
            return !mesh.vertices.empty() && !mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.placements &&
                !mesh.placements->values().empty();
        })) {
            failure = {"ray_geometry_unavailable", "The scene has no traceable indexed triangles and placements"};
            return false;
        }
        return true;
    }
    bool build_scene_draft(std::shared_ptr<const SceneGeometry> source_geometry,
        const PreparedImageUploads &uploads,
        SceneView request,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) {
        QCODEX_MEASURE_SCOPE(Preview::BuildSceneDraft);
        if (!source_geometry) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.scene.scene_geometry_is_unavailable")};
            return false;
        }
        draft.source = source_geometry;
        draft.prefix = prefix;
        draft.recipe = std::move(recipe);
        draft.frame = ViewConfiguration(std::move(request));
        auto &frame = draft.frame;
        const auto &geometry = *source_geometry;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!frame.extent.width || !frame.extent.height || prefix.empty()) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.scene.a_scene_needs_an_extent_and_identity")};
            return false;
        }
        auto &grid = draft.grid;
        frame.values.model = geometry.display_model;
        if (frame.technique != render::Technique::path_tracing && frame.material_display == MaterialDisplay::native) {
            frame.map_spot_lights = geometry.map_spot_lights;
            frame.map_light_profiles = geometry.map_light_profiles;
            if (frame.technique == render::Technique::forward) {
                frame.map_area_lighting = geometry.map_area_lighting;
                prepare_scene_irradiance(frame, geometry);
            }
        }
        if (frame.technique == render::Technique::forward &&
            (frame.material_display == MaterialDisplay::native ||
                frame.material_display == MaterialDisplay::geometry)) {
            frame.baked_volumes = geometry.baked_volumes;
            frame.surface_lightmaps = geometry.surface_lightmaps;
            if (frame.map_static_decals) {
                frame.decals = geometry.decals;
            }
        }
        if (frame.map_weather_row &&
            (!geometry.map_weather || *frame.map_weather_row >= geometry.map_weather->rows.size()) &&
            *frame.map_weather_row >= geometry.weather_cloud_shapes.size()) {
            operation_failure = {
                "invalid_capture_settings", "The selected World weather row is absent from the prepared map"};
            return false;
        }
        const auto weather = geometry.surface_weather(frame.map_weather_row, frame.map_weather_phase);
        frame.values.map_weather = {};
        frame.values.map_time[1] = 0.f;
        // 检查材质需要独立于全图包围盒的物理格距。
        frame.values.map_time[3] = geometry.map_scene ? geometry.source_units_per_meter : 0.f;
        frame.map_regional_rain.clear();
        frame.map_regional_rain_capacity = 0;
        frame.map_weather_regions.reset();
        frame.map_spatial_puddles = false;
        if (frame.map_surface_weather && frame.technique == render::Technique::forward &&
            frame.material_display == MaterialDisplay::native) {
            frame.map_classified_weather = frame.apply_map_classified_weather
                ? geometry.classified_weather_for_row(frame.map_weather_row)
                : nullptr;
            frame.map_weather_regions = geometry.weather_regions_for_row(frame.map_weather_row);
            frame.map_spatial_puddles =
                frame.map_surface_puddles && frame.map_weather_regions && frame.map_weather_regions->puddle_count != 0;
            frame.map_weather_depth = geometry.map_weather_depth;
            frame.map_regional_rain = geometry.regional_rain_volumes(
                frame.map_weather_row, frame.map_weather_phase, frame.map_surface_puddles);
            frame.map_regional_rain_capacity = geometry.regional_rain_capacity();
            const bool has_base_puddles = frame.map_surface_puddles && geometry.map_weather &&
                std::ranges::any_of(geometry.map_weather->rows, [](const asset::SceneWeatherRow &row) {
                return row.prepared_base_puddles().value_or(0.f) > 0.f;
            });
            if (frame.map_classified_weather || frame.map_regional_rain_capacity != 0 || has_base_puddles ||
                frame.map_spatial_puddles) {
                frame.map_weather_noise = geometry.map_weather_noise;
            }
            if (frame.map_global_wind) {
                frame.global_wind = geometry.global_wind;
            }
            const auto &eye = frame.values.camera_exposure;
            if (const auto *region = geometry.projected_weather_for_eye({eye[0], eye[1], eye[2]})) {
                frame.projected_weather = region->projection;
            }
            frame.values.map_weather[3] = frame.global_wind ? 1.f : 0.f;
            if (weather) {
                frame.values.map_weather[0] = weather->base_wetness;
                frame.values.map_weather[1] = weather->rain_strength.value_or(0);
                if (frame.map_surface_puddles) {
                    frame.values.map_time[1] = weather->base_puddles.value_or(0.f);
                }
            }
        }
        frame.auto_exposure = false;
        render::select_scene_effects(frame, geometry);
        if (frame.map_sky_sample) {
            const auto &eye = frame.values.camera_exposure;
            const auto *region =
                render::select_sky_region(geometry.sky_regions, geometry.display_model, {eye[0], eye[1], eye[2]});
            const auto *atlas = frame.map_environment_replay
                ? geometry.sky_for_atlas(frame.map_environment_replay->sky_atlas)
                : geometry.sky_for_region(region);
            if (!frame.map_sky || frame.environment || frame.technique == render::Technique::path_tracing || !atlas ||
                *frame.map_sky_sample > atlas->sampling[3]) {
                operation_failure = {"sky_sample_unavailable", "Requested map sky sample has no verified atlas input"};
                return false;
            }
            frame.values.map_environment[0] = *frame.map_sky_sample;
        }
        if (!prepare_view_configuration(frame, grid, operation_failure)) {
            return false;
        }
        const bool deferred = frame.technique == render::Technique::deferred;
        const bool path_tracing = frame.technique == render::Technique::path_tracing;
        if (frame.material_display != MaterialDisplay::native) {
            frame.denoise.enabled = false;
        }
        const bool ray_geometry = path_tracing;
        if (ray_geometry && !ray_technique_supported(geometry, frame.technique, operation_failure)) {
            return false;
        }
        auto &result = draft.result;
        if (frame.map_weather_depth) {
            result.map_weather_depth_resource = prefix + "/map-weather-depth";
        }
        if (frame.water_moment_sun_shadow_reference()) {
            result.map_water_sun_moments_resource = prefix + "/water-static-sun-moments";
        }
        result.updates = prepare_workbench_view(source_geometry, frame, prefix, result.execution.frame_inputs);
        ModelDraws model(draft, cancel);
        if (!model.begin(uploads, operation_failure)) {
            return false;
        }
        auto &plan = model.plan;
        auto &context = model.context;
        auto &materials = draft.materials;
        auto &draws = draft.draws;
        auto &planner = model.planner;
        auto &camera_materials = model.camera_materials;
        auto &material_ids = draft.recipe->material_ids;
        auto &instance_buffers = draft.recipe->instance_buffers;
        using Draw = SceneGeometryRecipe::Draw;
        DeferredReceiverTargets receiver_targets;
        const bool receiver_overlay_view = deferred && frame.material_display == MaterialDisplay::native;
        const auto gbuffers = deferred ? deferred_targets(plan, prefix, frame.extent) : std::array<std::string, 5>{};
        if (receiver_overlay_view && frame.map_static_decals && std::ranges::any_of(draws, [](const Draw &draw) {
            return draw.phase == receiver_overlay_phase;
        })) {
            const bool has_color = std::ranges::any_of(draws, [&](const Draw &draw) {
                const auto &overlay = materials[draw.material].instance->program->execution.receiver_overlay;
                return overlay && overlay->writes_color;
            });
            receiver_targets = deferred_receiver_targets(plan, prefix, frame.extent, has_color);
        }
        if (receiver_overlay_view && receiver_targets.source_material.empty() && frame.raw_outputs &&
            std::ranges::contains(frame.raw_outputs->resources, "receiver_source_material")) {
            receiver_targets.source_material = deferred_receiver_source(plan, prefix, frame.extent);
        }

        auto stencil = draft.stencil;
        auto depth_format = draft.depth_format;
        const auto hdr = prefix + "/hdr";
        const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        const auto depth = prefix + "/depth", scene = prefix + "/scene", nearest = prefix + "/scene-depth",
                   samples = prefix + "/sample-depth", visibility = prefix + "/visibility",
                   sample_visibility = prefix + "/sample-visibility";
        std::map<std::uint64_t, std::vector<PassBinding>> camera_surface_bindings;
        enum class SurfaceSubset {
            forward,
            gbuffer,
            residual
        };
        const auto append_draws =
            [&](int selected, diagnostics::Failure &failure, SurfaceSubset subset = SurfaceSubset::forward) {
            if (geometry.model_slots && !deferred && !path_tracing && !geometry.map_scene &&
                frame.baked_volumes.empty() && frame.surface_lightmaps.empty()) {
                return model.append(selected, failure);
            }
            QCODEX_MEASURE_SCOPE(Preview::AppendSceneDraws);
            for (const auto &d : model.ordered(selected)) {
                const auto &material = materials[d.material];
                const auto &e = material.instance->program->execution;
                const auto &receiver_overlay = e.receiver_overlay;
                const bool response = material.instance->program->surface_response &&
                    !material.instance->program->instance_schema.accumulation_mode &&
                    !preserve_order(*material.instance) &&
                    (material.instance->state.alpha == AlphaMode::opaque ||
                        material.instance->state.alpha == AlphaMode::cutout);
                if (deferred && selected == 0) {
                    if (subset == SurfaceSubset::forward && response) {
                        continue;
                    }
                    if (subset != SurfaceSubset::forward && !response) {
                        continue;
                    }
                    if (subset == SurfaceSubset::residual &&
                        !material.instance->program->conditional_surface_response) {
                        continue;
                    }
                }
                PassGraphics pass;
                if (!model.graphics(d, pass, failure)) {
                    return false;
                }
                if (receiver_overlay) {
                    pass.state.colors.resize(1);
                    pass.state.depth_bias_constant = receiver_overlay->depth_bias_constant;
                    pass.state.depth_bias_slope = receiver_overlay->depth_bias_slope;
                    if (receiver_overlay->writes_color) {
                        pass.colors = {{receiver_targets.smoothness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                            {receiver_targets.base_color, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}},
                            {receiver_targets.metalness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        pass.state.colors.resize(pass.colors.size(), pass.state.colors.front());
                    } else {
                        pass.colors = {{receiver_targets.normal, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        if (!receiver_targets.smoothness.empty()) {
                            pass.fragment = receiver_overlay->split_smoothness_fragment;
                            pass.colors.push_back({receiver_targets.smoothness, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                            pass.state.colors.push_back(pass.state.colors.front());
                        }
                    }
                    pass.bindings.push_back({3, 0, gbuffers[0]});
                    pass.bindings.push_back({3, 4, gbuffers[4]});
                }
                if (subset == SurfaceSubset::gbuffer) {
                    pass.fragment = receiver_targets.source_material.empty() ? "fs_gbuffer" : "fs_gbuffer_receiver";
                    pass.state.colors.clear();
                    pass.colors.clear();
                    pass.state.sample_shading = false;
                    for (std::size_t n = 0; n < gbuffers.size(); ++n) {
                        pass.state.colors.push_back({deferred_formats[n]});
                        pass.colors.push_back({gbuffers[n], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    }
                    pass.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
                    pass.colors.push_back({visibility, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    if (!receiver_targets.source_material.empty()) {
                        pass.state.colors.push_back({VK_FORMAT_R16G16B16A16_SFLOAT});
                        pass.colors.push_back({receiver_targets.source_material, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    }
                } else if (subset == SurfaceSubset::residual) {
                    pass.fragment = "fs_deferred_residual";
                }
                if (path_tracing) {
                    // 裁剪深度继续执行已验证的覆盖入口；颜色写入关闭，不向路径积分烘焙光照。
                    pass.fragment = material.instance->state.alpha == AlphaMode::cutout ? e.fragment : "fs_path_depth";
                    if (frame.material_display == MaterialDisplay::wire) {
                        pass.state.depth_write = false;
                    }
                    for (auto &color : pass.state.colors) {
                        color.blend.colorWriteMask = 0;
                    }
                }
                const auto name = d.name +
                    (subset == SurfaceSubset::gbuffer           ? "/gbuffer"
                            : subset == SurfaceSubset::residual ? "/forward-residual"
                                                                : "");
                if (!model.publish(selected, d, std::move(pass), name, failure)) {
                    return false;
                }
            }
            return true;
        };
        const auto append_wire = [&]() -> bool {
            for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &mesh = geometry.meshes[n];
                if (mesh.wire_indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                const auto material_id = material_ids.at(mesh.material.get());
                const auto &material = materials[material_id];
                const auto &execution = material.instance->program->execution;
                const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
                PassGraphics pass;
                pass.source = source(*material.instance);
                pass.vertex = execution.vertex;
                pass.fragment = execution.wire_fragment;
                pass.extent = frame.extent;
                pass.state = mesh.vertex_state;
                pass.state.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
                pass.state.samples = frame.samples;
                pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                pass.state.depth_format = depth_format;
                pass.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
                pass.state.depth_test = true;
                pass.state.depth_write = false;
                pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                pass.state.cull = VK_CULL_MODE_NONE;
                auto &blend = pass.state.colors[0].blend;
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                pass.colors = {{msaa, context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                pass.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                pass.bindings = context.frame_bindings;
                if (!mesh.lightmap_coordinates.empty()) {
                    bind_lightmap_coordinates(pass.bindings, base + "/lightmap-coordinates");
                }
                pass.bindings.insert(
                    pass.bindings.end(), material.bound.bindings.begin(), material.bound.bindings.end());
                pass.bindings.push_back({2, 0, geometry.model_slots ? base + "/draw" : prefix + "/draw"});
                if (execution.mesh_source_buffer && !mesh.source_buffer.empty()) {
                    pass.bindings.push_back({2, 2, base + "/source-buffer"});
                }
                std::vector<render::PassBinding> inputs;
                if (camera_materials.contains(material.id)) {
                    inputs = camera_surface_bindings.at(material.id);
                } else if (!planner->surface_bindings(material.id, inputs, operation_failure)) {
                    return false;
                }
                pass.bindings.insert(pass.bindings.end(), inputs.begin(), inputs.end());
                PassDraw draw;
                draw.vertex_buffers = {{0, base + "/vertices"}, {1, instance_buffers.at(mesh.placements.get())}};
                if (mesh.vertex_channels) {
                    draw.vertex_buffers.push_back({2, base + "/material-values"});
                }
                draw.index_buffer = base + "/wire";
                draw.count = static_cast<std::uint32_t>(mesh.wire_indices.size());
                draw.instances = static_cast<std::uint32_t>(mesh.placements->values().size());
                draw.visibility_key = draw.activity_key = static_cast<std::uint32_t>(n);
                pass.draws = {std::move(draw)};
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                plan.passes.push_back({prefix + "/wire/" + std::to_string(mesh.mesh), std::move(pass), {}, 4});
            }
            return true;
        };
        ViewPassRequest frame_request{frame,
            prefix,
            grid,
            stencil,
            std::ranges::any_of(draws,
                [](const auto &draw) {
            return draw.phase == 1;
        }),
            context.frame_bindings,
            receiver_targets};
        auto stages = view_pass_sequence(frame_request, gbuffers);
        std::optional<RenderPass> deferred_display;
        bool deferred_wire = false;
        for (auto &stage : stages) {
            if (auto *pass = std::get_if<RenderPass>(&stage)) {
                if (!camera_materials.empty() && pass->purpose == PassPurpose::display_composite) {
                    deferred_display = std::move(*pass);
                    continue;
                }
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                plan.passes.push_back(std::move(*pass));
                continue;
            }
            bool appended = false;
            switch (std::get<ViewContribution>(stage)) {
            case ViewContribution::inputs: {
                appended = planner->append_inputs(operation_failure);
                break;
            }
            case ViewContribution::gbuffer: {
                appended = append_draws(depth_only_phase, operation_failure) &&
                    append_draws(0, operation_failure, SurfaceSubset::gbuffer);
                break;
            }
            case ViewContribution::receiver_overlay: {
                appended = append_draws(receiver_overlay_phase, operation_failure);
                break;
            }
            case ViewContribution::residual: {
                appended = append_draws(0, operation_failure, SurfaceSubset::residual);
                break;
            }
            case ViewContribution::opaque: {
                appended = (deferred || append_draws(depth_only_phase, operation_failure)) &&
                    append_draws(0, operation_failure);
                break;
            }
            case ViewContribution::opaque_groups: {
                appended = planner->append_opaque_groups(operation_failure);
                break;
            }
            case ViewContribution::additive_groups: {
                appended = planner->append_additive_groups(operation_failure);
                break;
            }
            case ViewContribution::composite: {
                appended = append_draws(1, operation_failure);
                break;
            }
            case ViewContribution::transparent: {
                appended = append_draws(2, operation_failure);
                break;
            }
            case ViewContribution::wire: {
                deferred_wire = !camera_materials.empty();
                appended = deferred_wire || append_wire();
                break;
            }
            }
            if (!appended) {
                return false;
            }
        }

        PassPlan camera_plan;
        std::vector<ProcessingGroup> camera_groups;
        std::string camera_prefix;
        if (!camera_materials.empty()) {
            camera_prefix = prefix + "/camera-composition";
            if (!camera_composition_plan(frame,
                    camera_prefix,
                    prefix,
                    stencil,
                    materials,
                    camera_materials,
                    *planner,
                    camera_plan,
                    camera_groups,
                    camera_surface_bindings,
                    operation_failure,
                    cancel)) {
                return false;
            }
            result.execution.camera_composition_frame_uniform = camera_prefix + "/frame";
        }
        if (deferred_wire && !append_wire()) {
            return false;
        }
        if (deferred_display) {
            plan.passes.push_back(std::move(*deferred_display));
        }
        std::optional<render::RaySampleProcessing> sample_processing;
        if (path_tracing && !planner->path_sample_processing(sample_processing, operation_failure)) {
            return false;
        }
        auto &captured_groups = draft.captured_groups;
        if (frame.raw_outputs) {
            const std::vector<ProcessingGroup> *read_3;
            if (!planner->groups(read_3, operation_failure)) {
                return false;
            }
            captured_groups = *read_3;
            captured_groups.insert(captured_groups.end(), camera_groups.begin(), camera_groups.end());
        }
        planner.reset();
        result.execution.passes = std::move(plan);
        if (ray_geometry) {
            RayScenePlan rays;
            rays.technique = frame.technique;
            rays.prefix = prefix;
            rays.frame_uniform = result.execution.frame_uniform;
            rays.joints_buffer = result.execution.joints_buffer;
            rays.hdr = hdr;
            result.execution.denoise = frame.denoise;
            result.execution.denoise_buffer = prefix + "/path/denoise";
            rays.extent = frame.extent;
            rays.frame_bindings = context.frame_bindings;
            rays.deform = !geometry.skeleton.joints.empty();
            rays.batch_samples = frame.path_batch_samples;
            rays.max_depth = frame.path_max_depth;
            rays.sample_processing = std::move(sample_processing);
            for (std::uint32_t n = 0; n < geometry.meshes.size(); ++n) {
                const auto &mesh = geometry.meshes[n];
                if (mesh.indices.empty() || mesh.vertices.empty()) {
                    continue;
                }
                RaySceneMesh input;
                input.id = prefix + "/mesh/" + std::to_string(mesh.mesh);
                input.vertices = input.id + "/vertices";
                input.indices = input.id + "/indices";
                input.placements = instance_buffers.at(mesh.placements.get());
                input.visibility_key = n;
                input.vertex_count = static_cast<std::uint32_t>(mesh.vertices.size());
                input.triangle_count = static_cast<std::uint32_t>(mesh.indices.size() / 3);
                input.instances = mesh.placements;
                const auto &execution_material = materials.at(material_ids.at(mesh.material.get()));
                const auto &instance = *execution_material.instance;
                if (camera_materials.contains(execution_material.id) || instance.program->execution.receiver_overlay) {
                    continue;
                }
                input.two_sided = instance.state.two_sided;
                const auto &vertex_entry = instance.program->execution.vertex;
                input.skeletal_skinning = vertex_entry == "vs_main" || vertex_entry == "vs_main_dual";
                input.cutout = instance.state.alpha == AlphaMode::cutout;
                input.transmission = instance.program->ray_transmission;
                input.front = mesh.vertex_state.front;
                const auto &execution = instance.program->execution;
                const bool donor = rays.sample_processing && instance.program->ray_components &&
                    execution.contribution && execution.contribution->group == rays.sample_processing->group;
                const auto phase = rays.sample_processing ? (donor ? "ray_screen_donor" : "ray_screen")
                                                          : (path_tracing || input.cutout ? "ray" : "main");
                const auto &hit_phase = instance.program->phase(phase);
                input.hit_source = {instance.program->execution.id + "/" + phase,
                    std::shared_ptr<const std::string>(instance.program, &hit_phase.source.text)};
                input.hit_bindings = execution_material.bound.bindings;
                if (execution.mesh_source_buffer && !mesh.source_buffer.empty()) {
                    input.hit_bindings.push_back({2, 2, input.id + "/source-buffer"});
                }
                if (mesh.vertex_channels) {
                    input.hit_bindings.push_back({3, 15, input.id + "/material-values"});
                }
                rays.meshes.push_back(std::move(input));
            }
            if (!append_ray_technique(result.execution.passes, rays, operation_failure)) {
                return false;
            }

            if (path_tracing) {
                result.execution.path_batch_samples = frame.path_batch_samples;
            }
        }
        if (!camera_plan.passes.empty()) {
            const auto display =
                std::ranges::find(result.execution.passes.passes, PassPurpose::display_composite, &RenderPass::purpose);
            if (display == result.execution.passes.passes.end()) {
                operation_failure = {"invalid_render_input", "Camera composition requires the final display boundary"};
                return false;
            }
            result.execution.passes.passes.insert(display,
                std::make_move_iterator(camera_plan.passes.begin()),
                std::make_move_iterator(camera_plan.passes.end()));
            result.execution.passes.resources.insert(result.execution.passes.resources.end(),
                std::make_move_iterator(camera_plan.resources.begin()),
                std::make_move_iterator(camera_plan.resources.end()));
        }
        draft.camera_composition_prefix = std::move(camera_prefix);
        return model.complete(operation_failure);
    }
    bool Workbench::plan_scene(std::shared_ptr<const SceneGeometry> geometry,
        const PreparedImageUploads &uploads,
        SceneView frame,
        std::string prefix,
        ScenePlan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) const {
        return plan_model(build_scene_draft,
            std::move(geometry),
            uploads,
            std::move(frame),
            std::move(prefix),
            operation_output,
            operation_failure,
            cancel,
            std::move(recipe));
    }
    jobs::Work<ScenePlan> Workbench::prepare_scene_async(std::shared_ptr<const SceneGeometry> geometry,
        std::shared_ptr<const PreparedImageUploads> uploads,
        SceneView frame,
        std::string prefix,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) const {
        return prepare_model_async(build_scene_draft,
            std::move(geometry),
            std::move(uploads),
            std::move(frame),
            std::move(prefix),
            cancel,
            std::move(recipe));
    }
}
