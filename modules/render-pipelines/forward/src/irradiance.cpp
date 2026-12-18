#include <qcodex/forward/irradiance.hpp>
#include <qcodex/forward/scene_techniques.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
namespace qcodex::pipeline {
    using namespace render;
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

    }

    void prepare_scene_irradiance(ViewConfiguration &frame, const SceneGeometry &geometry) {
        if (!frame.map_environment_replay) {
            frame.map_reflection_lighting = geometry.map_reflection_lighting;
        }
        const auto light_state = frame.map_environment_replay ? frame.map_environment_replay->light_state : 0;
        frame.values.map_environment_gain[1] = geometry.surface_lightmap_scale(light_state).value_or(1.f);
        frame.map_sky_irradiance = frame.map_sky_irradiance_fallback_override
            ? frame.map_sky_irradiance_fallback_override
            : geometry.sky_irradiance_for_state(light_state);
    }

    void IrradianceView::prepare(
        const ViewConfiguration &frame, const std::string &prefix, std::vector<std::string> &inputs) {
        if (frame.map_reflection_lighting) {
            map_reflection_lighting = frame.map_reflection_lighting;
            map_reflection_buffer = prefix + "/map-reflection-probes";
        }
        map_sky_irradiance = frame.map_sky_irradiance;
        if (frame.map_sky_irradiance && frame.map_sky_irradiance->updates_parameters()) {
            map_sky_irradiance_parameters = render::map_sky_irradiance_parameters_resource(prefix);
        }

        for (const auto *resource : {&map_reflection_buffer, &map_sky_irradiance_parameters}) {
            if (!resource->empty()) {
                inputs.push_back(*resource);
            }
        }
    }
    bool IrradianceView::write(PassRenderer &execution,
        SceneFrame &frame,
        const FrameSnapshot &snapshot,
        const VisibilityView &visibility_view_value,
        ViewObservations &observations,
        diagnostics::Failure &operation_failure) const {
        const auto &lighting = snapshot.lighting;
        const auto mode = snapshot.mode;
        frame.map_environment[3] = lighting.map_baked_lighting
            ? float((lighting.map_baked_volumes ? 1u : 0u) | (lighting.map_surface_lightmap ? 2u : 0u))
            : 0.0f;
        frame.map_environment_gain[1] = lighting.map_surface_lightmap_scale.value_or(frame.map_environment_gain[1]);
        frame.map_environment_gain[2] =
            map_sky_irradiance && lighting.map_sky_irradiance && lighting.map_baked_lighting && mode == SurfaceMode::lit
            ? 1.f
            : 0.f;
        frame.map_environment_gain[3] =
            frame.map_environment_gain[2] > 0.f && map_sky_irradiance->blocks && lighting.map_sky_irradiance_blocks
            ? 1.f
            : 0.f;

        observations.map_sky_fallback_region.reset();
        observations.map_sky_projected_boundary.reset();
        if (frame.map_environment_gain[2] > 0.f && !map_sky_irradiance_parameters.empty()) {
            const auto &sky = *map_sky_irradiance;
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
                    map_sky_irradiance_parameters, std::as_bytes(std::span(&params, 1)), operation_failure)) {
                return false;
            }
            observations.map_sky_fallback_region = region;
            if (sky.boundary_projection) {
                observations.map_sky_projected_boundary = params.boundary;
            }
        }
        if (map_reflection_lighting) {
            const bool enabled = lighting.map_reflection_probes && mode == SurfaceMode::lit;
            const auto probes = enabled ? std::span<const MapReflectionProbe>(map_reflection_lighting->probes)
                                        : std::span<const MapReflectionProbe>();
            const bool linear_sampling = !map_reflection_lighting->surface_ggx;
            const auto baked_modes = static_cast<unsigned>(frame.map_environment[3]);
            const bool has_direct_sky =
                frame.map_environment_gain[2] > 0.f && map_sky_irradiance->parameters.direct_world != 0;
            // FF24 表面三图和烘焙体都能提供限幅所需的原始照度，像素再核对实际接收面。
            const bool has_receiver_irradiance = baked_modes != 0 || (linear_sampling && has_direct_sky);
            auto selected = reflection_frame(probes, visibility_view_value, has_receiver_irradiance);
            observations.map_reflection_selected = selected.front().indices[3];
            if (linear_sampling) {
                selected.front().indices[3] |= map_reflection_linear_sampling;
            }
            if (!execution.write_buffer(map_reflection_buffer, std::as_bytes(std::span(selected)), operation_failure)) {
                return false;
            }
            const auto active =
                std::span<const MapReflectionProbe>(selected).first(observations.map_reflection_selected);
            observations.map_reflection_irradiance_limited_selected =
                static_cast<std::uint32_t>(std::ranges::count_if(active, [](const MapReflectionProbe &probe) {
                return probe.inverse_fade_negative[3] != 0.f;
            }));
        }
        return true;
    }
}
