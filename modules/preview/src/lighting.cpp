#include <qcodex/preview/lighting.hpp>
#include "capture/vector.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::preview {
    LightingOptions default_lighting() {
        const auto light =
            [](const char *name, float az, float el, float intensity, bool area, float width, float height) {
            LightOptions l;
            l.name = name;
            l.azimuth = az;
            l.elevation = el;
            l.intensity = intensity;
            l.area = area;
            l.width = width;
            l.height = height;
            return l;
        };
        LightingOptions value;
        for (auto &rig : value.rigs) {
            LightOptions l;
            l.name = "Sun";
            rig.lights.push_back(l);
        }
        value.rigs[1].lights = {light("Key", -50, 40, 5, true, 3, 3),
            light("Fill", -145, 15, 2, true, 4, 4),
            light("Rim", 70, 30, 6, true, 1.5f, 4)};
        value.rigs[2].lights = {
            light("Softbox Left", -40, 25, 6, true, 4, 5), light("Softbox Right", -140, 35, 4, true, 4, 5)};
        value.rigs[3].lights = {light("Rim", 65, 20, 9, true, 1.5f, 5), light("Fill", -60, 25, 1.5f, true, 4, 4)};
        value.rigs[4].lights = {light("Sun", -60, 50, 4, false, 1, 1)};
        value.rigs[4].environment = true;
        value.rigs[4].strength = .5f;
        value.rigs[5].lights = {
            light("Neutral Left", -40, 35, 4, true, 5, 5), light("Neutral Right", 140, 35, 4, true, 5, 5)};
        value.rigs[6].lights.clear();
        value.rigs[6].environment = true;
        return value;
    }

    bool validate_lighting(const RigOptions &rig, diagnostics::Failure &failure) {
        if (!std::isfinite(rig.exposure) || !std::isfinite(rig.angle) || !std::isfinite(rig.strength) ||
            rig.strength < 0 || rig.lights.size() > max_stored_lights) {
            failure = {"invalid_configuration", "Invalid lighting rig"};
            return false;
        }
        if (std::ranges::count_if(rig.lights, [](const auto &light) {
            return light.enabled;
        }) > render::max_scene_lights) {
            failure = {"lighting_capacity_exceeded",
                "Lighting rig exceeds the supported enabled light count: " + std::to_string(render::max_scene_lights)};
            return false;
        }
        for (const auto &light : rig.lights) {
            if (!std::isfinite(light.azimuth) || !std::isfinite(light.elevation) || !std::isfinite(light.intensity) ||
                !std::isfinite(light.distance) || !std::isfinite(light.width) || !std::isfinite(light.height) ||
                light.intensity < 0 || light.distance <= 0 || light.width <= 0 || light.height <= 0 ||
                std::ranges::any_of(light.color, [](float c) {
                return !std::isfinite(c) || c < 0;
            })) {
                failure = {"invalid_configuration", "Invalid lighting source"};
                return false;
            }
        }
        return true;
    }
    bool validate_lighting(const LightingOptions &lighting, diagnostics::Failure &failure) {
        if (lighting.preset < 0 || std::size_t(lighting.preset) >= lighting.rigs.size()) {
            failure = {"invalid_configuration", "Invalid lighting preset"};
            return false;
        }
        for (const auto &rig : lighting.rigs) {
            if (!validate_lighting(rig, failure)) {
                return false;
            }
        }
        return true;
    }
    bool prepare_lighting(
        const RigOptions &rig, bool y_up, render::SceneLighting &output, diagnostics::Failure &failure) {
        if (!validate_lighting(rig, failure)) {
            return false;
        }
        render::SceneLighting out;
        out.exposure = rig.exposure;
        out.environment_enabled = rig.environment;
        out.environment_background = rig.background;
        out.environment_rotation = rig.angle * std::numbers::pi_v<float> / 180;
        out.environment_strength = rig.strength;
        const auto linear = [](float value) {
            return value <= .04045f ? value / 12.92f : std::pow((value + .055f) / 1.055f, 2.4f);
        };
        const auto source_basis = [y_up](Vector3 value) {
            if (y_up) {
                return Vector3{value.x(), value.z(), -value.y()};
            }
            return value;
        };
        for (const auto &light : rig.lights) {
            if (light.enabled) {
                const auto az = light.azimuth * std::numbers::pi_v<float> / 180,
                           el = light.elevation * std::numbers::pi_v<float> / 180;
                Vector3 direction{std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)};
                const auto up = std::abs(direction.z()) < .99f ? Vector3{0, 0, 1} : Vector3{0, 1, 0};
                const auto u = Vector3::crossProduct(up, direction).normalized();
                const auto v = Vector3::crossProduct(direction, u);
                const auto source = source_basis(direction) * (light.area ? light.distance : 1.f);
                auto &gpu = out.lights[out.count++];
                gpu.source = {source.x(), source.y(), source.z(), light.area ? 1.f : 0.f};
                if (light.area) {
                    const auto source_u = source_basis(u) * light.width;
                    const auto source_v = source_basis(v) * light.height;
                    gpu.axis_u = {source_u.x(), source_u.y(), source_u.z(), 0};
                    gpu.axis_v = {source_v.x(), source_v.y(), source_v.z(), 0};
                }
                gpu.radiance = {linear(light.color[0]) * light.intensity,
                    linear(light.color[1]) * light.intensity,
                    linear(light.color[2]) * light.intensity,
                    0};
            }
        }
        // 参考灯架仅在方向光唯一时指定主光，多个候选不按顺序猜测。
        for (std::uint32_t i = 0; i < out.count; ++i) {
            if (out.lights[i].source[3] == 0) {
                if (out.sun_light) {
                    out.sun_light.reset();
                    break;
                }
                out.sun_light = i;
            }
        }
        output = out;
        return true;
    }
}
