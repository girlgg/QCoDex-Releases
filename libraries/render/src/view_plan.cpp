#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <set>
namespace qcodex::render {
    WaterReflectionDepth water_reflection_depth_layout(VkExtent2D extent) {
        WaterReflectionDepth layout;
        while (extent.width && extent.height && layout.count < layout.levels.size()) {
            const auto cells = std::uint64_t(extent.width) * extent.height;
            if (cells > UINT32_MAX - layout.size) {
                return {};
            }
            layout.levels[layout.count++] = {extent.width, extent.height, layout.size, 0};
            layout.size += static_cast<std::uint32_t>(cells);
            if (extent.width == 1 && extent.height == 1) {
                layout.levels.front().padding = layout.count;
                return layout;
            }
            extent = {extent.width / 2 + extent.width % 2, extent.height / 2 + extent.height % 2};
        }
        return {};
    }

    bool prepare_view_configuration(
        ViewConfiguration &frame, std::array<std::uint32_t, 2> &grid, diagnostics::Failure &operation_failure) {
        if (frame.technique != Technique::forward && frame.technique != Technique::deferred &&
            frame.technique != Technique::path_tracing) {
            operation_failure = {"invalid_render_input", "Unknown or removed render technique"};
            return false;
        }
        const bool deferred = frame.technique == Technique::deferred;
        const bool path_tracing = frame.technique == Technique::path_tracing;
        const bool ray_geometry = path_tracing;
        if (!frame.extent.width || !frame.extent.height) {
            operation_failure = {"invalid_render_input", "A view needs a nonzero extent"};
            return false;
        }
        switch (frame.samples) {
        case VK_SAMPLE_COUNT_1_BIT: {
            grid = {1, 1};
            break;
        }
        case VK_SAMPLE_COUNT_2_BIT: {
            grid = {2, 1};
            break;
        }
        case VK_SAMPLE_COUNT_4_BIT: {
            grid = {2, 2};
            break;
        }
        case VK_SAMPLE_COUNT_8_BIT: {
            grid = {4, 2};
            break;
        }
        default: {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.scene.scene_depth_supports_1_2_4_or_8_samples")};
            return false;
        }
        }
        if (frame.extent.width > UINT32_MAX / grid[0] || frame.extent.height > UINT32_MAX / grid[1] ||
            frame.lights.size() > UINT32_MAX) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.scene.scene_extent_or_light_count_overflows")};
            return false;
        }
        if (frame.water_reflection_reference() && !water_reflection_depth_layout(frame.extent).count) {
            operation_failure = {"invalid_render_input", "Water reflection depth exceeds its index range"};
            return false;
        }
        frame.values.viewport = {frame.extent.width, frame.extent.height, 0, 0};
        frame.values.light_count[0] = static_cast<std::uint32_t>(frame.lights.size());
        frame.values.light_count[2] = frame.samples;
        frame.values.map_environment[2] = frame.map_spot_lights.empty() ? 0.0f : 1.0f;
        frame.values.diffuse_sh =
            frame.environment ? frame.environment->diffuse_sh : decltype(frame.values.diffuse_sh){};
        if (!frame.environment) {
            frame.values.environment[1] = 0;
            frame.values.environment[2] = 0;
        }
        if (deferred && frame.samples != VK_SAMPLE_COUNT_1_BIT) {
            operation_failure = diagnostics::Failure{
                "deferred_msaa_unsupported", "Deferred views currently require single-sample surface buffers"};
            return false;
        }
        if (path_tracing && (!frame.path_batch_samples || !frame.path_max_depth)) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Path tracing needs nonzero sample batches and maximum depth"};
            return false;
        }
        if (ray_geometry && frame.samples != VK_SAMPLE_COUNT_1_BIT) {
            operation_failure = diagnostics::Failure{
                "ray_msaa_unsupported", "Ray rendering currently uses single-sample raster depth and overlays"};
            return false;
        }
        return true;
    }
    std::vector<ViewPassStep> view_pass_sequence(
        const ViewPassRequest &request, const std::array<std::string, 5> &gbuffers) {
        const auto &frame = request.frame;
        const auto &prefix = request.prefix;
        const bool deferred = frame.technique == Technique::deferred;
        const auto depth_format = request.stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
        const auto stencil = request.stencil;
        const auto hdr = prefix + "/hdr", depth = prefix + "/depth", visibility = prefix + "/visibility";
        const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        std::vector<ViewPassStep> result{ViewContribution::inputs};
        PassGraphics clear;
        clear.source =
            PassSource{"scene-background.hlsl", std::make_shared<const std::string>(scene_shader_source(false))};
        clear.vertex = "vs_background";
        clear.fragment = "fs_background";
        clear.extent = frame.extent;
        clear.state.samples = frame.samples;
        clear.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        clear.state.depth_format = depth_format;
        clear.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
        clear.draws = {{}};
        clear.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
        clear.colors = {{msaa, msaa == hdr ? "" : hdr, VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        clear.bindings = request.frame_bindings;
        const auto bind_sky = [&](PassGraphics &pass, const SkyAtlas &atlas, std::uint32_t index) {
            const auto sky = sky_atlas_prefix(prefix, index);
            pass.vertex = "vs_sky_atlas";
            pass.fragment = atlas.packed_hemispheres ? "fs_sky_packed_hemispheres" : "fs_sky_atlas";
            pass.draws.front().first_instance = index;
            pass.bindings = {{0, 0, prefix + "/frame"},
                {0, 3, sky + "/sky-atlas"},
                {0, 5, prefix + "/sampler"},
                {0, 10, sky + "/sky-sampling"}};
            if (atlas.motion) {
                pass.fragment = "fs_sky_sequence";
                pass.bindings = {{0, 0, prefix + "/frame"},
                    {0, 5, prefix + "/sampler"},
                    {0, 10, sky + "/sky-sampling"},
                    {0, 11, sky + "/sky-atlas"},
                    {0, 12, sky + "/sky-motion"},
                    {0, 13, sky + "/sky-motion-coefficients"}};
            } else if (atlas.panorama) {
                pass.fragment = "fs_sky_panorama";
                pass.bindings = {{0, 0, prefix + "/frame"},
                    {0, 3, sky + "/sky-atlas"},
                    {0, 5, prefix + "/environment-sampler"},
                    {0, 30, sky + "/sky-gradient"},
                    {0, 31, sky + "/sky-mask"},
                    {0, 32, sky + "/sky-angles"},
                    {0, 33, sky + "/sky-panorama-mapping"},
                    {0, 34, prefix + "/sampler"}};
            }
            if (atlas.mask_blend) {
                pass.fragment = "fs_sky_mask_blend";
                pass.bindings.push_back({0, 14, sky + "/sky-blend-color"});
                pass.bindings.push_back({0, 15, sky + "/sky-blend-mask"});
                pass.bindings.push_back({0, 16, sky + "/sky-blend-sampling"});
            }
            if (atlas.distortion) {
                pass.fragment = "fs_sky_distortion";
                pass.bindings.push_back({0, 62, sky + "/sky-distortion-vectors"});
                pass.bindings.push_back({0, 63, sky + "/sky-distortion-blend"});
                pass.bindings.push_back({0, 64, sky + "/sky-distortion-sampling"});
            }
        };
        if (frame.sky_atlas) {
            bind_sky(clear, *frame.sky_atlas, 0);
        }
        clear.state.colors.push_back({VK_FORMAT_R32G32B32A32_UINT});
        clear.state.colors.back().blend.colorWriteMask = 0;
        clear.colors.push_back({visibility, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
        result.emplace_back(RenderPass{prefix + "/clear", clear});
        clear.depth.reset();
        clear.state.depth_format = VK_FORMAT_UNDEFINED;
        clear.state.stencil_format = VK_FORMAT_UNDEFINED;
        clear.state.colors.resize(1);
        clear.colors.resize(1);
        clear.colors.front().load = VK_ATTACHMENT_LOAD_OP_LOAD;
        for (std::uint32_t i = 0; i < frame.sky_alternatives.size(); ++i) {
            bind_sky(clear, *frame.sky_alternatives[i], i + 1);
            result.emplace_back(RenderPass{sky_atlas_prefix(prefix, i + 1) + "/background", clear});
        }

        if (deferred) {
            for (const auto &image : gbuffers) {
                result.emplace_back(RenderPass{image + "/clear", PassImageClear{image, {0, 0, 0, 0}}});
            }
        }

        if (deferred) {
            result.emplace_back(ViewContribution::gbuffer);
            result.emplace_back(deferred_lighting_pass(prefix, frame.extent, hdr, request.frame_bindings, gbuffers));
            result.emplace_back(ViewContribution::residual);
        }
        result.emplace_back(ViewContribution::opaque);
        const auto water_pass = [&] {
            const bool terrain = frame.water_coverage->heights.has_value();
            const bool waves = frame.water_wave_reference();
            PassGraphics water;
            water.source = PassSource{
                "map-water.hlsl", std::make_shared<const std::string>(frame_shader_source(FrameShader::map_water))};
            if (waves) {
                water.vertex = terrain ? "vs_water_wave_height_coverage" : "vs_water_wave_coverage";
            } else {
                water.vertex = terrain ? "vs_water_height_coverage" : "vs_water_coverage";
            }
            if (frame.water_reflection_reference()) {
                water.fragment = frame.water_reflection_brdf_reference() ? "fs_water_depth_reflection_brdf"
                                                                         : "fs_water_depth_reflection";
            } else {
                water.fragment = frame.map_water_transmission ? "fs_water_depth_transmission" : "fs_water_coverage";
            }
            if (frame.water_hg_phase_reference()) {
                water.fragment += "_hg";
            }
            if (frame.water_moving_normal_reference()) {
                water.fragment += "_flow";
            }
            water.extent = frame.extent;
            water.state.samples = frame.samples;
            water.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            water.state.depth_format = depth_format;
            water.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
            water.state.depth_test = true;
            water.state.depth_write = true;
            water.depth = PassDepth{depth};
            water.colors = {{msaa, msaa == hdr ? "" : hdr, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            water.bindings = {{0, 0, prefix + "/frame"},
                {0, 5, prefix + "/sampler"},
                {0, 14, prefix + "/water-tiles"},
                {0, 15, prefix + "/water-masks"},
                {0, 61, prefix + "/water-layer-pages"}};
            if (terrain) {
                water.bindings.push_back({0, 16, prefix + "/water-heights"});
            }
            if (frame.map_water_transmission) {
                water.bindings.push_back({0, 2, prefix + "/lights"});
                water.bindings.push_back({0, 8, prefix + "/sample-depth"});
                water.bindings.push_back({0, 36, prefix + "/scene"});
                water.bindings.push_back({0, 38, prefix + "/water-optical-layers"});
                water.bindings.push_back({0, 39, prefix + "/water-optical-masks"});
                if (frame.water_hg_phase_reference()) {
                    water.bindings.push_back({0, 54, prefix + "/water-hg-phase"});
                }
                if (waves) {
                    water.bindings.push_back({0, 51, prefix + "/water-waves"});
                    water.bindings.push_back({0, 52, prefix + "/water-wave-frame"});
                }
                if (frame.water_reflection_reference()) {
                    water.bindings.push_back({0, 49, prefix + "/water-reflection-depth"});
                    water.bindings.push_back({0, 50, prefix + "/water-reflection-levels"});
                    if (frame.water_reflection_brdf_reference()) {
                        water.bindings.push_back({0, 53, prefix + "/water-environment-brdf"});
                    }
                }
                if (frame.water_moving_normal_reference()) {
                    water.bindings.push_back({0, 55, prefix + "/water-flow-images"});
                    water.bindings.push_back({0, 56, prefix + "/water-moving-normal-images"});
                    water.bindings.push_back({0, 57, prefix + "/water-flow-tiles"});
                    water.bindings.push_back({0, 58, prefix + "/water-moving-normal-layers"});
                    water.bindings.push_back({0, 59, prefix + "/water-moving-normal-frame"});
                    water.bindings.push_back({0, 60, prefix + "/water-moving-normal-sampler"});
                }
            }
            PassDraw draw;
            draw.count = terrain || waves ? 16 * 16 * 6 : 6;
            draw.instances = static_cast<std::uint32_t>(frame.water_coverage->tiles.size());
            water.draws.push_back(std::move(draw));
            return RenderPass{
                prefix + (frame.map_water_transmission ? "/water-transmission" : "/water-coverage"), std::move(water)};
        };
        if (frame.water_coverage && !frame.map_water_transmission) {
            result.emplace_back(water_pass());
        }
        result.emplace_back(depth_reconstruction(frame, prefix, request.sample_grid, false));
        result.emplace_back(depth_reconstruction(frame, prefix, request.sample_grid, true));
        result.emplace_back(visibility_reconstruction(frame, prefix, request.sample_grid));
        result.emplace_back(ViewContribution::opaque_groups);
        if (request.opaque_snapshot || frame.map_water_transmission) {
            result.emplace_back(RenderPass{prefix + "/opaque-snapshot", PassImageCopy{hdr, prefix + "/scene"}, {}, 3});
        }
        if (frame.water_reflection_reference()) {
            const auto layout = water_reflection_depth_layout(frame.extent);
            const PassSource shader{"map-water-depth.hlsl",
                std::make_shared<const std::string>(frame_shader_source(FrameShader::map_water_depth))};
            for (std::uint32_t index = 0; index < layout.count; ++index) {
                const auto &level = layout.levels[index];
                const auto name = prefix + "/water-depth/" + std::to_string(index);
                PassCompute pass{shader,
                    index == 0 ? "cs_water_depth_seed" : "cs_water_depth_reduce",
                    {level.width / 8 + (level.width % 8 != 0), level.height / 8 + (level.height % 8 != 0), 1},
                    {{0, 0, name + "/level"}, {0, 2, prefix + "/water-reflection-depth"}}};
                if (index == 0) {
                    pass.bindings.push_back({0, 1, prefix + "/scene-depth"});
                }
                result.emplace_back(RenderPass{name, std::move(pass)});
            }
        }
        if (frame.map_water_transmission) {
            result.emplace_back(water_pass());
        }
        result.emplace_back(ViewContribution::additive_groups);
        result.emplace_back(ViewContribution::composite);
        result.emplace_back(ViewContribution::transparent);
        result.emplace_back(ViewContribution::wire);
        if (frame.atmospheric_fog) {
            result.emplace_back(atmospheric_fog_pass(frame, prefix));
        }
        if (frame.cloud_shape) {
            result.emplace_back(cloud_shape_pass(frame, prefix));
        }
        if (frame.veil) {
            for (auto &pass : veil_filter_passes(frame, prefix)) {
                result.emplace_back(std::move(pass));
            }
        }
        if (frame.local_exposure) {
            for (auto &pass : local_exposure_passes(frame, prefix)) {
                result.emplace_back(std::move(pass));
            }
        }
        result.emplace_back(display_composite(frame, prefix));
        return result;
    }
    bool view_shader_requests(const render::PassPlan &plan,
        std::vector<shader::Request> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        ViewShaderSelection selection) {
        // Compile only entries present in this instance's actual processing plan.
        // The backend coordinates independent CPU jobs; no worker waits on its lane.
        std::vector<shader::Request> requests;
        std::set<std::tuple<const std::string *, std::string, shader::Stage>> requested;
        const auto request = [&](const PassSource &src,
                                 const std::string &entry,
                                 shader::Stage stage,
                                 diagnostics::Failure &callback_failure) -> bool {
            if (cancel.stop_requested()) {
                callback_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!src.text) {
                callback_failure = diagnostics::Failure{"invalid_content", "Scene pass has no shader source"};
                return false;
            }
            if (requested.emplace(src.text.get(), entry, stage).second) {
                requests.emplace_back(src.name, src.text, entry, stage);
            }
            return true;
        };
        for (const auto &pass : plan.passes) {
            const bool reconstruction = pass.purpose == PassPurpose::opaque_depth ||
                pass.purpose == PassPurpose::opaque_samples || pass.purpose == PassPurpose::opaque_visibility;
            if (reconstruction != (selection == ViewShaderSelection::opaque_reconstruction)) {
                continue;
            }
            if (const auto *p = std::get_if<PassGraphics>(&pass.value)) {
                if (!request(p->source, p->vertex, shader::Stage::vertex, operation_failure)) {
                    return false;
                }

                if (!request(p->source, p->fragment, shader::Stage::fragment, operation_failure)) {
                    return false;
                }

            } else if (const auto *compute = std::get_if<PassCompute>(&pass.value)) {
                if (!request(compute->source, compute->entry, shader::Stage::compute, operation_failure)) {
                    return false;
                }
            }
        }
        operation_output = std::move(requests);
        return true;
    }

    bool complete_opaque_depth_requirements(PassPlan &plan,
        const std::string &prefix,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        bool capture_sample_depth) {
        const auto nearest = prefix + "/scene-depth", samples = prefix + "/sample-depth",
                   sample_visibility = prefix + "/sample-visibility";
        bool needs_nearest = false, needs_samples = capture_sample_depth, needs_visibility = false,
             opaque_complete = false;
        for (const auto &pass : plan.passes) {
            if ((cancel).stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }

            if (pass.purpose == PassPurpose::opaque_depth) {
                const auto *graphics = std::get_if<PassGraphics>(&pass.value);
                opaque_complete |= graphics && std::ranges::any_of(graphics->colors, [&](const auto &color) {
                    return color.image == nearest;
                });
                continue;
            }
            if (pass.purpose == PassPurpose::opaque_samples || pass.purpose == PassPurpose::opaque_visibility) {
                continue;
            }
            const auto inspect = [&](const PassSource &src,
                                     const std::string &entry,
                                     shader::Stage stage,
                                     const auto &bindings,
                                     diagnostics::Failure &callback_failure) -> bool {
                shader::SharedArtifact artifact;
                if (!prepare_pass_shader(plan, src, entry, stage, artifact, callback_failure, cancel)) {
                    return false;
                }
                for (const auto &r : artifact->reflection.resources) {
                    const auto bound = std::ranges::find_if(bindings, [&](const auto &b) {
                        return b.group == r.group && b.binding == r.binding;
                    });
                    if (bound == bindings.end()) {
                        continue;
                    }
                    if (bound->resource == nearest || bound->resource == samples ||
                        bound->resource == sample_visibility) {
                        if (!opaque_complete) {
                            callback_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.scene.scene_depth_is_read_before_opaque_completion_an_explicit_prepass_is_required",
                                    {src.name})};
                            return false;
                        }
                        needs_nearest |= bound->resource == nearest;
                        needs_samples |= bound->resource == samples;
                        needs_visibility |= bound->resource == sample_visibility;
                    }
                }
                return true;
            };
            if (const auto *p = std::get_if<PassGraphics>(&pass.value)) {
                if (!inspect(p->source, p->vertex, shader::Stage::vertex, p->bindings, failure)) {
                    return false;
                }

                if (!inspect(p->source, p->fragment, shader::Stage::fragment, p->bindings, failure)) {
                    return false;
                }

            } else if (const auto *compute = std::get_if<PassCompute>(&pass.value)) {
                if (!inspect(compute->source, compute->entry, shader::Stage::compute, compute->bindings, failure)) {
                    return false;
                }
            }
        }
        std::erase_if(plan.passes, [&](const auto &p) {
            const auto *graphics = std::get_if<PassGraphics>(&p.value);
            if (!graphics) {
                return false;
            }
            return std::ranges::any_of(graphics->colors, [&](const auto &color) {
                return (!needs_nearest && p.purpose == PassPurpose::opaque_depth && color.image == nearest) ||
                    (!needs_samples && p.purpose == PassPurpose::opaque_samples && color.image == samples) ||
                    (!needs_visibility && p.purpose == PassPurpose::opaque_visibility &&
                        color.image == sample_visibility);
            });
        });
        std::erase_if(plan.resources, [&](const auto &r) {
            return (!needs_nearest && r.id == nearest) || (!needs_samples && r.id == samples) ||
                (!needs_visibility && r.id == sample_visibility);
        });
        return true;
    }
} // namespace qcodex::render
