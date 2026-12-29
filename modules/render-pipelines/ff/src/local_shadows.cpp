#include "local_shadows.hpp"
#include <qcodex/render/camera.hpp>
#include <qcodex/render/scene_source.hpp>
#include <algorithm>
#include <cmath>

namespace qcodex::pipeline::ff {
    using namespace render;
    namespace {
        /// @brief 在来源空间按六个齐次裁剪面剔除，不借用相机可见实例。
        bool intersects(const Matrix &m, const SpatialBounds &box) {
            for (unsigned plane = 0; plane < 6; ++plane) {
                const auto distance = [&](unsigned column) {
                    const auto row = plane / 2;
                    return (plane == 4 ? 0.f : m[column * 4 + 3]) + (plane % 2 ? -1.f : 1.f) * m[column * 4 + row];
                };
                float maximum = distance(3);
                for (unsigned j = 0; j < 3; ++j) {
                    float v = distance(j);
                    maximum += v * (v < 0 ? box.min[j] : box.max[j]);
                }
                if (maximum < 0) {
                    return false;
                }
            }
            return true;
        }
    }
    bool LocalShadows::enabled(const SceneDraft &draft) {
        const auto &frame = draft.frame;
        if (!frame.spot_shadow_lights.empty() || draft.source->light_regions.empty() ||
            !LightGrid::capacity(frame.extent.width, frame.extent.height, *draft.source)) {
            return false;
        }
        return std::ranges::any_of(draft.source->light_regions, [](const auto &r) {
            return r.enabled && r.shadow_near > 0;
        });
    }
    LocalShadows::Projection LocalShadows::project(const SceneGeometry &scene, std::size_t i) {
        const auto &r = scene.light_regions[i];
        const auto &light = scene.map_spot_lights[i];
        const auto &axis = light.direction_cone_scale;
        const auto &p = light.position_inverse_radius;
        const auto &s = light.segment_cone_bias;
        if (!r.enabled || !(r.shadow_near > 0 && axis[3] > 0 && p[3] > 0)) {
            return {};
        }
        const float cosine = -s[3] / axis[3];
        const float radius = 1 / p[3];
        if (!(cosine > 0 && cosine < 1 && radius > r.shadow_near)) {
            return {};
        }
        // FF24 05824fdf，t20 的两列已包含 NDC 到纹理的变换，这里保留 Vulkan 裁剪坐标。
        const float cot = cosine / std::sqrt(1 - cosine * cosine);
        const float offset = (light.falloff[1] + std::hypot(s[0], s[1], s[2])) * cot;
        auto up = r.shadow_up;
        const float length = std::hypot(up[0], up[1], up[2]);
        if (!(length > 0)) {
            return {};
        }
        for (auto &v : up) {
            v /= length;
        }
        Projection result;
        result.a = -(offset + r.shadow_near) / (radius - r.shadow_near);
        result.b = -result.a * (offset + radius);
        const auto &model = scene.display_model;
        const float scale = std::hypot(model[0], model[1], model[2]);
        // 来源法线偏移为 0.001 / 来源半径，转回显示距离时还需乘一次缩放。
        result.normal = .001f * scale * scale * p[3];
        result.bias = r.shadow_bias;
        result.search = std::max(2.f / 1024, r.shadow_filter);
        result.width = light.falloff[1];
        result.wide = r.wide_filter;
        result.segment = {s[0], s[1], s[2], 0};
        result.center = p;
        auto &m = result.clip;
        for (unsigned j = 0; j < 3; ++j) {
            const unsigned k = (j + 1) % 3, l = (j + 2) % 3;
            const float origin = p[j] + axis[j] * offset;
            result.origin[j] = origin;
            m[4 * j] = cot * (up[k] * axis[l] - up[l] * axis[k]);
            m[4 * j + 1] = cot * up[j];
            m[4 * j + 2] = -axis[j] * result.a;
            m[4 * j + 3] = -axis[j];
            m[12] -= m[4 * j] * origin;
            m[13] -= m[4 * j + 1] * origin;
            m[15] += axis[j] * origin;
        }
        m[14] = result.a * m[15] + result.b;
        if (!std::ranges::all_of(m, [](float x) {
            return std::isfinite(x);
        })) {
            return {};
        }
        return result;
    }
    bool LocalShadows::prepare(ModelDraws &model, diagnostics::Failure &failure) {
        auto &draft = model.draft;
        if (!enabled(draft)) {
            return true;
        }
        const auto &scene = *draft.source;
        auto &inputs = draft.result.execution.frame_inputs;
        params = draft.prefix + "/ff-local-projections";
        const auto atlas = draft.prefix + "/ff-local-atlas";
        constexpr VkExtent2D extent{8192, 16384};
        vulkan::ImageDescription image{extent,
            VK_FORMAT_D16_UNORM,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT};
        constexpr auto features = VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT;
        model.plan.resources.push_back({atlas, PassImage{image, {}, features}, false, ResourceLifetime::transient});
        std::vector<std::pair<unsigned, Matrix>> frusta;
        for (unsigned i = 0; i < scene.light_regions.size(); ++i) {
            const auto &projection = projections.emplace_back(project(scene, i));
            if (projection.b > 0) {
                frusta.emplace_back(i, multiply(projection.clip, scene.display_model));
            }
        }
        static_assert(sizeof(Projection) == 144);
        inputs.push_back(params);
        model.plan.resources.push_back(
            {params, PassBuffer{projections.size() * sizeof(Projection), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT}});
        bool clear = true;
        for (const auto &d : model.ordered(0)) {
            const auto &mesh = scene.meshes[d.mesh];
            const auto &instance = draft.materials[d.material].instance;
            if (mesh.dynamic_capacity || !mesh.sun_depth || instance != mesh.material ||
                (instance->state.alpha != materials::AlphaMode::opaque &&
                    instance->state.alpha != materials::AlphaMode::cutout) ||
                !instance->program->surface_response || instance->program->conditional_surface_response) {
                continue;
            }
            PassGraphics pass;
            if (!model.graphics(d, pass, failure)) {
                return false;
            }
            Batch batch{d.name + "/local-instances", d.mesh, {}};
            const auto boxes = mesh.placements->placement_bounds();
            for (const auto &draw : pass.draws) {
                for (unsigned j = draw.first_instance; j < draw.first_instance + draw.instances; ++j) {
                    for (const auto &[index, clip] : frusta) {
                        if (j >= boxes.size() || intersects(clip, boxes[j])) {
                            batch.pairs.push_back({index, j});
                        }
                    }
                }
            }
            if (batch.pairs.empty()) {
                continue;
            }
            surface_program(draft, *instance->program, pass);
            pass.bindings.push_back({0, 150, params});
            const auto &sun = *mesh.sun_depth;
            pass.vertex = sun.vertex_weight ? "ff_local_weighted" : "ff_local_vertex";
            pass.fragment = sun.coverage == asset::SunCoverage::solid ? "ff_local_solid" : "ff_local_threshold";
            pass.extent = extent;
            pass.colors.clear();
            pass.state = draft.materials[d.material].meshes[d.draw].vertex_layout;
            pass.state.cull = sun.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
            pass.state.depth_format = VK_FORMAT_D16_UNORM;
            pass.state.depth_test = pass.state.depth_write = true;
            pass.depth = PassDepth{atlas, clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, 0};
            clear = false;
            // 同一次绘制的连续放置范围拥有相同顶点、索引和绕序。只上传本帧分到页的副本。
            pass.draws.resize(1);
            auto &draw = pass.draws.front();
            draw.visibility_key.reset();
            draw.first_instance = 0;
            draw.instances = static_cast<unsigned>(batch.pairs.size());
            draw.uploaded_instances = {{batch.buffer, static_cast<unsigned>(sizeof(SceneInstance))}};
            for (auto &[binding, buffer] : draw.vertex_buffers) {
                if (binding == 1) {
                    buffer = batch.buffer;
                }
            }
            inputs.push_back(batch.buffer);
            model.plan.resources.push_back({batch.buffer,
                PassBuffer{batch.pairs.size() * sizeof(SceneInstance), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT}});
            model.plan.passes.push_back({d.name + "/local-depth", std::move(pass)});
            batches.push_back(std::move(batch));
        }
        if (clear) {
            PassGraphics pass;
            pass.source = {
                "composite.hlsl", std::make_shared<const std::string>(frame_shader_source(FrameShader::composite))};
            pass.vertex = "vs_main";
            pass.extent = extent;
            pass.state.depth_format = VK_FORMAT_D16_UNORM;
            pass.state.depth_test = pass.state.depth_write = true;
            pass.depth = PassDepth{atlas, VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
            model.plan.passes.push_back({atlas + "/clear", std::move(pass)});
        }
        return true;
    }
    bool LocalShadows::write(PassRenderer &execution,
        const SceneGeometry &scene,
        const SceneFrame &frame,
        const VisibilityView &view,
        const LightGrid &grid,
        ViewObservations &observations,
        diagnostics::Failure &failure) const {
        if (params.empty()) {
            return true;
        }
        auto current = projections;
        auto &ids = observations.local_shadow_ids;
        ids.clear();
        observations.local_shadow_instances = 0;
        if (frame.map_environment[1] != 0 && frame.map_environment[2] != 0) {
            for (unsigned j = 0; j < grid.words[4] && ids.size() < 128; ++j) {
                const auto i = grid.words[6 + j];
                if (current[i].b > 0) {
                    ids.push_back(scene.light_regions[i].record_id);
                    current[i].page = static_cast<unsigned>(ids.size());
                }
            }
        }
        if (!execution.write_buffer(params, std::as_bytes(std::span(current)), failure)) {
            return false;
        }
        std::vector<SceneInstance> values;
        for (const auto &batch : batches) {
            values.clear();
            const auto &mesh = scene.meshes[batch.mesh];
            if (mesh.lod_level == mesh.placements->reference_level(view)) {
                for (auto pair : batch.pairs) {
                    if (current[pair.light].page) {
                        auto &v = values.emplace_back(mesh.placements->values()[pair.placement]);
                        // 深度入口不读烘焙光。仅在投影副本中借用该整数字段传递来源下标。
                        v.baked_sample = pair.light;
                    }
                }
            }
            observations.local_shadow_instances += static_cast<unsigned>(values.size());
            if (!execution.write_buffer(batch.buffer, std::as_bytes(std::span(values)), failure)) {
                return false;
            }
        }
        return true;
    }
}
