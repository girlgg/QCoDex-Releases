#include <qcodex/forward/reference.hpp>
#include <algorithm>
#include <cmath>
namespace qcodex::pipeline {
    using namespace render;
    bool write_reference_frame(render::PassRenderer &execution,
        render::SceneFrame &frame,
        const render::FrameSnapshot &snapshot,
        const SceneGeometry &scene_geometry,
        render::Technique technique,
        bool has_environment,
        std::uint64_t frame_ordinal,
        const std::string &lights_buffer,
        const std::string &exposure_buffer,
        diagnostics::Failure &operation_failure) {
        const auto &lighting = snapshot.lighting;
        const auto &eye = snapshot.eye;
        const auto mode = snapshot.mode;
        std::copy(eye.begin(), eye.end(), frame.camera_exposure.begin());
        frame.camera_exposure[3] = lighting.exposure;
        frame.light_count[0] = lighting.count;
        frame.environment[0] = lighting.environment_rotation;
        frame.environment[1] = has_environment && lighting.environment_enabled ? lighting.environment_strength : 0;
        frame.environment[2] =
            has_environment && lighting.environment_enabled && lighting.environment_background ? 1.f : 0.f;
        // 球谐系数只用 xyz。w 保存灯架的三个独立增益、背景上下端线性颜色。
        frame.diffuse_sh[0][3] = lighting.diffuse_gain;
        frame.diffuse_sh[1][3] = lighting.specular_gain;
        frame.diffuse_sh[2][3] = lighting.background_gain;
        if (lighting.backdrop != 0) {
            frame.environment[2] = lighting.backdrop == 1 ? 2.f : 3.f;
        }
        for (unsigned i = 0; i < 3; ++i) {
            frame.diffuse_sh[3 + i][3] = lighting.background_top[i];
            frame.diffuse_sh[6 + i][3] = lighting.background_bottom[i];
        }
        frame.viewport[3] = static_cast<std::uint32_t>(mode) | (lighting.environment_illumination ? 0u : 256u);
        frame.frame_sequence = {static_cast<std::uint32_t>(frame_ordinal),
            static_cast<std::uint32_t>(frame_ordinal >> 32),
            snapshot.collision_selection,
            0};
        frame.water_sunlight = {};
        if (technique == Technique::forward) {
            frame.light_count[3] = lighting.map_directional_lighting ? 1u : 0u;
            if (mode == SurfaceMode::lit && lighting.material_view == 0 && lighting.map_directional_lighting &&
                lighting.water_sunlight) {
                const auto &sun = *lighting.water_sunlight;
                if (sun.radius_radians) {
                    const float radius = *sun.radius_radians;
                    frame.water_sunlight = {std::sin(radius), std::cos(radius), std::tan(radius), sun.smoothness_scale};
                } else {
                    frame.water_sunlight = {-1.0f, 0.0f, 0.0f, sun.smoothness_scale};
                }
            }
        }
        frame.map_environment[1] = lighting.map_spot_lighting ? 1.0f : 0.0f;
        const auto *sky_region = select_sky_region(scene_geometry.sky_regions, scene_geometry.display_model, eye);
        frame.frame_sequence[3] =
            snapshot.map_sky_atlas_override.value_or(sky_region ? sky_region->atlas.value_or(UINT32_MAX) : 0);
        if (snapshot.map_sky_sample) {
            frame.map_environment[0] = *snapshot.map_sky_sample;
        }
        frame.map_weather[2] = technique == Technique::forward && std::isfinite(snapshot.map_time_seconds)
            ? static_cast<float>(std::fmod(snapshot.map_time_seconds, 43200.0))
            : 0.f;
        frame.map_environment_gain[0] = snapshot.map_cloud_directional_gain.value_or(-1.f);
        const auto map_time = static_cast<float>(snapshot.map_time_seconds);
        const auto material_time = static_cast<float>(snapshot.material_time_seconds);
        frame.map_time[0] = std::isfinite(map_time) ? map_time : 0.0f;
        frame.map_time[2] = std::isfinite(material_time) ? material_time : 0.0f;
        frame.environment[3] = mode == render::SurfaceMode::wire ? 7.f
            : mode == render::SurfaceMode::unlit                 ? 1.f
                                                                 : float(lighting.material_view);
        if (!execution.write_buffer(lights_buffer, std::as_bytes(std::span(lighting.lights)), operation_failure)) {
            return false;
        }

        const std::array<float, 4> exposure{lighting.exposure,
            mode == render::SurfaceMode::lit ? 1.f : 0.f,
            static_cast<float>(lighting.material_view),
            0};
        if (!execution.write_buffer(exposure_buffer, std::as_bytes(std::span(exposure)), operation_failure)) {
            return false;
        }
        return true;
    }
}
