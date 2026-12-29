#include "sun.hpp"
#include <qcodex/render/scene_source.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace qcodex::pipeline::ff {
    using namespace render;
    namespace {
        constexpr std::uint32_t edge = 2048, spot_edge = 512;
        struct SunFrame {
            Matrix clip{};
            std::array<std::uint32_t, 2> light{};
            // 静态投影缺少原帧的分辨率与增益调制，与预通道采用相同的预览系数。
            float width_scale = 1.0f;
            float mip_factor = 1.0f;
            std::uint32_t sample_phase = 5;
            std::uint32_t dither = 0;
            std::array<float, 2> extent{};
        };

        float dot(Point3 a, Point3 b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        Point3 cross(Point3 a, Point3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }

        Point3 transform(const Matrix &m, Point3 p) {
            Point3 out;
            for (unsigned i = 0; i < 3; ++i) {
                out[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
            }
            return out;
        }

        void include_point(std::optional<SpatialBounds> &box, Point3 p) {
            if (!box) {
                box = SpatialBounds{p, p};
                return;
            }
            for (unsigned i = 0; i < 3; ++i) {
                box->min[i] = std::min(box->min[i], p[i]);
                box->max[i] = std::max(box->max[i], p[i]);
            }
        }

        Point3 corner(const SpatialBounds &box, unsigned mask) {
            Point3 p;
            for (unsigned i = 0; i < 3; ++i) {
                p[i] = (mask & (1u << i)) ? box.max[i] : box.min[i];
            }
            return p;
        }

        SunFrame projection(SpatialBounds box,
            const std::optional<SpatialBounds> &receivers,
            const SceneFrame &frame,
            const SceneLighting &lighting,
            unsigned level) {
            const auto &model = frame.model;
            if (!lighting.sun_light || *lighting.sun_light >= lighting.count) {
                return {};
            }
            const auto index = *lighting.sun_light;
            const auto &light = lighting.lights[index];
            const auto &l = light.source;
            const auto length = std::hypot(l[0], l[1], l[2]);
            if (l[3] != 0 || !std::isfinite(length) || length <= 0 ||
                !(light.radiance[0] > 0 || light.radiance[1] > 0 || light.radiance[2] > 0)) {
                return {};
            }
            const Point3 f{-l[0] / length, -l[1] / length, -l[2] / length};
            auto right = cross(f, std::abs(f[2]) < 0.99f ? Point3{0, 0, 1} : Point3{0, 1, 0});
            const auto norm = std::sqrt(dot(right, right));
            for (auto &v : right) {
                v /= norm;
            }
            const std::array<Point3, 3> axes{right, cross(right, f), f};
            const auto light_bounds = [&](const SpatialBounds &region) {
                std::optional<SpatialBounds> range;
                for (unsigned i = 0; i < 8; ++i) {
                    const auto p = transform(model, corner(region, i));
                    include_point(range, {dot(right, p), dot(axes[1], p), dot(f, p)});
                }
                return *range;
            };
            auto extent = light_bounds(box);
            if (receivers) {
                // 地形只限制太阳投影的平面范围，保留相机之外模型投影所需的深度。
                const auto caster = extent;
                box = *receivers;
                extent = light_bounds(box);
                extent.min[2] = std::min(caster.min[2], extent.min[2]);
                extent.max[2] = std::max(caster.max[2], extent.max[2]);
            }
            const auto &lo = extent.min;
            const auto &hi = extent.max;
            // 最外级覆盖有限场景。内级只收紧 XY，保留屏外投影体的完整深度范围。
            const float span = std::max({hi[0] - lo[0], hi[1] - lo[1], 0.0001f});
            // 以跨度所在二进制数量级的 1/256 向上取整，减小姿态微动带来的缩放。
            if (!std::isfinite(span)) {
                return {};
            }
            const float unit = std::ldexp(1.0f, std::ilogb(span) - 8);
            const float step = std::ceil(span / unit) * unit / (edge - 4);
            const float depth = hi[2] - lo[2] + 4 * step;
            if (!std::isfinite(step) || !std::isfinite(depth) || depth <= 0) {
                return {};
            }
            const auto local_step = std::ldexp(step, -static_cast<int>(level));
            Point3 focus{};
            if (level) {
                // 预览场景没有原关卡分区。沿视线在场景中心与局部半径中取较近位置。
                const auto &m = frame.inverse_view_projection;
                Point3 forward{};
                Point3 delta{};
                for (unsigned i = 0; i < 3; ++i) {
                    forward[i] = m[12 + i] * m[11] - m[8 + i] * m[15];
                    focus[i] = frame.camera_exposure[i];
                }
                const auto center = transform(model,
                    {(box.min[0] + box.max[0]) * 0.5f,
                        (box.min[1] + box.max[1]) * 0.5f,
                        (box.min[2] + box.max[2]) * 0.5f});
                const float forward_length = std::sqrt(dot(forward, forward));
                if (!(forward_length > 0.0f)) {
                    return {};
                }
                for (unsigned i = 0; i < 3; ++i) {
                    forward[i] /= forward_length;
                    delta[i] = center[i] - focus[i];
                }
                const auto distance = std::clamp(dot(forward, delta), 0.0f, local_step * (edge / 2));
                for (unsigned i = 0; i < 3; ++i) {
                    focus[i] += forward[i] * distance;
                }
            }
            SunFrame result;
            result.light[0] = index + 1;
            for (unsigned i = 0; i < 3; ++i) {
                const float scale = i == 2 ? -1 / depth : 2 / (local_step * edge);
                for (unsigned j = 0; j < 3; ++j) {
                    result.clip[4 * j + i] = axes[i][j] * scale;
                }
                const auto desired = level ? std::clamp(dot(axes[i], focus), lo[i], hi[i]) : (lo[i] + hi[i]) * 0.5f;
                const auto center = (std::floor(desired / local_step) + 0.5f) * local_step;
                result.clip[12 + i] = i == 2 ? (hi[i] + 2 * step) / depth : -center * scale;
                if (!std::isfinite(result.clip[12 + i])) {
                    return {};
                }
            }
            result.clip[15] = 1;
            return result;
        }
    }

    SunProjection::SunProjection(const SceneGeometry &scene, const SceneView &view)
        : sample_phase(view.shadow_sample_phase), dither(view.shadow_dither) {
        std::unordered_set<const InstanceSet *> visited;
        for (const auto &mesh : scene.meshes) {
            if (!mesh.placements || !visited.insert(mesh.placements.get()).second) {
                continue;
            }
            for (const auto &box : mesh.placements->placement_bounds()) {
                include_point(bounds, box.min);
                include_point(bounds, box.max);
            }
        }
    }

    bool SunProjection::write(PassRenderer &execution,
        std::span<const std::string> ids,
        const SceneFrame &frame,
        const FrameSnapshot &snapshot,
        std::span<const Matrix> joints,
        const std::optional<SpatialBounds> &receivers,
        std::vector<Matrix> &clips,
        diagnostics::Failure &failure) const {
        auto box = bounds ? bounds : receivers;
        if (bounds && snapshot.pose && snapshot.lighting.sun_light) {
            // 仅以姿态调色板扩展包围盒，实际着色仍读取本帧最终顶点。
            for (const auto &joint : joints) {
                for (unsigned i = 0; i < 8; ++i) {
                    include_point(box, transform(joint, corner(*bounds, i)));
                }
            }
        }
        clips.clear();
        for (unsigned level = 0; level < ids.size(); ++level) {
            auto data = box ? projection(*box, receivers, frame, snapshot.lighting, level) : SunFrame{};
            clips.push_back(data.clip);
            data.light[1] = snapshot.lighting.material_view;
            data.sample_phase = sample_phase;
            data.dither = dither;
            data.extent = {edge, edge};
            if (!execution.write_buffer(ids[level], std::as_bytes(std::span(&data, 1)), failure)) {
                return false;
            }
        }
        return true;
    }

    void bind_sun_depth(PassGraphics &pass, const std::string &prefix, std::uint32_t levels, bool transmission) {
        if (transmission) {
            for (unsigned i = 0; i < levels; ++i) {
                const auto suffix = i ? "-" + std::to_string(i) : "";
                pass.bindings.push_back({0, 134 + i, prefix + "/ff-sun-depth" + suffix + "/transmission"});
            }
        }
        pass.bindings.push_back({0, 114, prefix + "/ff-sun-depth"});
        pass.bindings.push_back({0, 115, prefix + "/ff-sun-compare"});
        for (unsigned level = 1; level < levels; ++level) {
            const auto suffix = "-" + std::to_string(level);
            pass.bindings.push_back({0, 119 + 2 * level, prefix + "/ff-sun" + suffix});
            pass.bindings.push_back({0, 120 + 2 * level, prefix + "/ff-sun-depth" + suffix});
        }
    }

    /// @brief 锥光轴朝向发光端。以原位置、轴偏移和锥外角构造视图私有的逆深度投影。
    static bool cone_projection(const MapSpotLight &light, unsigned index, SunFrame &out) {
        const auto &axis = light.direction_cone_scale;
        if (!(axis[3] > 0.0f && light.position_inverse_radius[3] > 0.0f)) {
            return false;
        }
        const auto cosine = -light.segment_cone_bias[3] / axis[3];
        if (!(cosine > 0 && cosine < 1)) {
            return false;
        }
        const float scale = cosine / std::sqrt(1 - cosine * cosine);
        const float offset = light.radiance_cone_offset[3];
        const float far_z = 1 / light.position_inverse_radius[3] + offset;
        if (!std::isfinite(far_z) || far_z <= 0) {
            return false;
        }
        // 预览分配独立 D16 页，近面取照射距离的 1/1024。
        const float near_z = far_z / 1024;
        const float a = -near_z / (far_z - near_z);
        const Point3 forward{-axis[0], -axis[1], -axis[2]};
        auto right = cross(forward, std::abs(forward[2]) < 0.99f ? Point3{0, 0, 1} : Point3{0, 1, 0});
        const auto length = std::sqrt(dot(right, right));
        if (!(length > 0)) {
            return false;
        }
        Point3 origin;
        for (unsigned j = 0; j < 3; ++j) {
            right[j] /= length;
            origin[j] = light.position_inverse_radius[j] + axis[j] * offset;
        }
        const auto up = cross(right, forward);
        for (unsigned j = 0; j < 3; ++j) {
            out.clip[4 * j] = scale * right[j];
            out.clip[4 * j + 1] = scale * up[j];
            out.clip[4 * j + 2] = a * forward[j];
            out.clip[4 * j + 3] = forward[j];
        }
        out.clip[12] = -scale * dot(right, origin);
        out.clip[13] = -scale * dot(up, origin);
        out.clip[15] = -dot(forward, origin);
        out.clip[14] = a * (out.clip[15] - far_z);
        out.light[0] = index + 1;
        return std::ranges::all_of(out.clip, [](float v) {
            return std::isfinite(v);
        });
    }

    bool transmits(const materials::MaterialProgram &program) {
        return program.defaults.contains("bind_transmission") &&
            std::ranges::find(program.instance_schema.textures, "transmission", &materials::TextureSlot::name) !=
            program.instance_schema.textures.end();
    }

    static bool transmission_draw(const SceneDraft &draft, const ModelDraws::Draw &draw) {
        return draw.phase >= 0 && draw.phase <= 2 && transmits(*draft.materials[draw.material].instance->program);
    }

    /// @brief 只有固定视图明确关闭太阳且没有锥形投影时，才可省去全场景投影体。
    static bool needs_casters(const SceneDraft &draft) {
        return !draft.frame.fixed_visibility || !draft.frame.fixed_without_sun ||
            !draft.frame.spot_shadow_lights.empty();
    }

    bool has_transmission(const SceneDraft &draft) {
        if (!needs_casters(draft)) {
            return false;
        }
        return std::ranges::any_of(draft.draws, [&](const auto &draw) {
            return transmission_draw(draft, draw);
        });
    }

    /// @brief 四个带符号余弦系数在灯空间逐片累加。无透射绘制时不分配附件。
    static bool append_transmission(ModelDraws &model,
        const std::string &params,
        const std::string &map,
        unsigned size,
        unsigned projection_index,
        diagnostics::Failure &failure) {
        auto &draft = model.draft;
        const auto target = map + "/transmission";
        constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
        bool clear = true;
        for (const auto &draw : draft.draws) {
            if (!transmission_draw(draft, draw)) {
                continue;
            }
            if (clear) {
                vulkan::ImageDescription desc{{size, size},
                    format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT};
                model.plan.resources.push_back({target,
                    PassImage{desc, {}, VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BLEND_BIT},
                    false,
                    ResourceLifetime::transient});
            }
            PassGraphics pass;
            if (!model.graphics(draw, pass, failure)) {
                return false;
            }
            const auto &material = draft.materials[draw.material];
            surface_program(draft, *material.instance->program, pass);
            pass.bindings.push_back({0, 113, params});
            pass.vertex = "ff_transmission_vertex";
            pass.fragment = "ff_transmission_coefficients";
            pass.extent = {size, size};
            pass.depth = PassDepth{map, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
            pass.colors = {{target, "", clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            pass.state = material.meshes[draw.draw].vertex_layout;
            pass.state.depth_format = VK_FORMAT_D16_UNORM;
            pass.state.depth_test = true;
            pass.state.depth_write = false;
            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
            pass.state.cull = VK_CULL_MODE_NONE;
            pass.state.colors = {{format}};
            auto &blend = pass.state.colors.front().blend;
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.srcAlphaBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            for (auto &item : pass.draws) {
                item.visibility_key.reset();
                if (!item.uploaded_instances) {
                    item.projection_index = projection_index;
                }
            }
            model.plan.passes.push_back({draw.name + "/" + target, std::move(pass)});
            ++*draft.result.updates->observations.transmission_draws;
            clear = false;
        }
        return true;
    }

    static bool append_projection(ModelDraws &model,
        Terrain &terrain,
        const std::string &params,
        const std::string &map,
        unsigned projection_index,
        const SunFrame *spot,
        diagnostics::Failure &failure) {
        auto &draft = model.draft;
        const auto size = spot ? spot_edge : edge;
        PassBuffer buffer;
        buffer.size = sizeof(SunFrame);
        buffer.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        if (spot) {
            const auto bytes = std::as_bytes(std::span(spot, 1));
            buffer.initial.assign(bytes.begin(), bytes.end());
        }
        model.plan.resources.push_back({params, std::move(buffer), spot != nullptr});
        vulkan::ImageDescription desc{{size, size},
            VK_FORMAT_D16_UNORM,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT};
        constexpr auto required = VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT;
        model.plan.resources.push_back({map, PassImage{desc, {}, required}, false, ResourceLifetime::transient});
        bool clear = true;
        const auto casters = needs_casters(draft) ? model.ordered(0) : std::vector<ModelDraws::Draw>{};
        for (const auto &d : casters) {
            const auto &mesh = draft.source->meshes[d.mesh];
            const auto &instance = draft.materials[d.material].instance;
            if (!mesh.sun_depth || instance != mesh.material ||
                (instance->state.alpha != materials::AlphaMode::opaque &&
                    instance->state.alpha != materials::AlphaMode::cutout) ||
                !instance->program->surface_response || instance->program->conditional_surface_response) {
                continue;
            }
            PassGraphics pass;
            if (!model.graphics(d, pass, failure)) {
                return false;
            }
            surface_program(draft, *instance->program, pass);
            pass.bindings.push_back({0, 113, params});
            const auto &sun = *mesh.sun_depth;
            if (sun.coverage == asset::SunCoverage::solid) {
                pass.vertex = "ff_sun_vertex";
                pass.fragment.clear();
            } else {
                // 同一材质的相机与灯可以独立裁剪。入口选择只影响此次绘制，不改变共享源码。
                pass.vertex = sun.vertex_weight ? "ff_sun_weighted" : "ff_sun_unit";
                switch (sun.coverage) {
                case asset::SunCoverage::threshold:
                    pass.fragment = "ff_sun_threshold";
                    break;
                case asset::SunCoverage::footprint:
                    pass.fragment = "ff_sun_footprint";
                    break;
                case asset::SunCoverage::dimension_gain:
                    pass.fragment = "ff_sun_dimension_gain";
                    break;
                case asset::SunCoverage::clamped_dimension_gain:
                    pass.fragment = "ff_sun_clamped_dimension_gain";
                    break;
                default:
                    continue;
                }
            }
            pass.extent = {size, size};
            pass.colors.clear();
            pass.state = draft.materials[d.material].meshes[d.draw].vertex_layout;
            pass.state.cull = sun.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
            pass.state.depth_format = VK_FORMAT_D16_UNORM;
            pass.state.depth_test = pass.state.depth_write = true;
            pass.state.depth_bias_slope = -2;
            pass.depth = PassDepth{map, clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, 0};
            clear = false;
            for (auto &draw : pass.draws) {
                draw.visibility_key.reset();
                if (!draw.uploaded_instances) {
                    draw.projection_index = projection_index;
                }
            }
            model.plan.passes.push_back({d.name + "/" + params, std::move(pass)});
        }
        if (terrain.active()) {
            terrain.shadow(model, map, size, clear, spot ? &spot->clip : nullptr);
        } else if (clear) {
            // 即使没有合格投影体，也不能读取上帧深度。
            PassGraphics pass;
            pass.source = {
                "composite.hlsl", std::make_shared<const std::string>(frame_shader_source(FrameShader::composite))};
            pass.vertex = "vs_main";
            pass.extent = {size, size};
            pass.state.depth_format = VK_FORMAT_D16_UNORM;
            pass.state.depth_test = pass.state.depth_write = true;
            pass.depth = PassDepth{map, VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
            model.plan.passes.push_back({params + "/clear", std::move(pass)});
        }
        return !needs_casters(draft) || append_transmission(model, params, map, size, projection_index, failure);
    }

    bool append_sun(
        ModelDraws &model, Terrain &terrain, std::vector<Matrix> &spot_clips, diagnostics::Failure &failure) {
        const auto &prefix = model.draft.prefix;
        model.draft.result.updates->observations.transmission_draws = 0;
        const auto levels = model.draft.frame.sun_cascades;
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.compareEnable = VK_TRUE;
        sampler.compareOp = VK_COMPARE_OP_GREATER;
        model.plan.resources.push_back({prefix + "/ff-sun-compare", sampler, true});
        for (unsigned level = 0; level < levels; ++level) {
            const auto suffix = level ? "-" + std::to_string(level) : "";
            if (!append_projection(model,
                    terrain,
                    prefix + "/ff-sun" + suffix,
                    prefix + "/ff-sun-depth" + suffix,
                    level,
                    nullptr,
                    failure)) {
                return false;
            }
        }
        const auto &frame = model.draft.frame;
        for (std::size_t slot = 0; slot < frame.spot_shadow_lights.size(); ++slot) {
            const auto index = frame.spot_shadow_lights[slot];
            SunFrame projection;
            if (slot >= 4 || index >= frame.map_spot_lights.size() ||
                std::ranges::count(frame.spot_shadow_lights, index) != 1 ||
                !cone_projection(frame.map_spot_lights[index], index, projection)) {
                failure = {"ff_spot_shadow", "Expected up to four distinct, projectable native spot light indices"};
                return false;
            }
            projection.sample_phase = frame.shadow_sample_phase;
            projection.dither = frame.shadow_dither;
            projection.extent = {spot_edge, spot_edge};
            const auto id = prefix + "/ff-spot-" + std::to_string(slot);
            spot_clips.push_back(projection.clip);
            if (!append_projection(
                    model, terrain, id, id + "/depth", levels + static_cast<unsigned>(slot), &projection, failure)) {
                return false;
            }
        }
        return true;
    }
}
