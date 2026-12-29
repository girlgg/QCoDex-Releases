#include <qcodex/preview/lighting.hpp>
#include "capture/vector.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::preview {
    LightingOptions default_lighting() {
        using Color = std::array<float, 3>;
        // 表内为线性灯色，编辑器与配置按 sRGB 保存。
        const auto light = [](const char *name,
                               float az,
                               float el,
                               float intensity,
                               float width,
                               float height,
                               Color rgb = Color{1, 1, 1}) {
            LightOptions l;
            l.name = name;
            l.azimuth = az;
            l.elevation = el;
            l.intensity = intensity;
            l.area = width > 0;
            if (l.area) {
                l.width = width;
                l.height = height;
            }
            for (int i = 0; i < 3; ++i) {
                l.color[i] = rgb[i] <= .0031308f ? rgb[i] * 12.92f : 1.055f * std::pow(rgb[i], 1.f / 2.4f) - .055f;
            }
            return l;
        };
        LightingOptions value;
        value.rigs.resize(lighting_presets.size());
        auto &r = value.rigs;
        for (auto &rig : r) {
            rig.environment = true;
            rig.follow_camera = true;
            rig.backdrop = 2;
        }
        r[0].lights = {light("Key", -49, 24, 1.05f, 3.4f, 3.8f, {1, .94f, .87f}),
            light("Rim", 96, 20, 2.3f, 1.15f, 4, {.66f, .85f, 1})};
        r[0].strength = .24f;
        r[1].lights = {light("Key", -13, 22, .9f, 4, 4), light("Edge", -127, 25, 1.7f, 1, 4)};
        r[1].studio = 3;
        r[1].strength = .34f;
        r[2].lights = {
            light("Key", 24, 22, .83f, 3, 4, {.94f, .97f, 1}), light("Strip", -119, 15, 2.2f, 1, 4, {.79f, .91f, 1})};
        r[2].studio = 2;
        r[2].strength = .28f;
        r[2].specular_gain = 1.45f;
        r[3].lights = {
            light("Key", 37, 17, 1.2f, 3, 4, {.72f, .88f, 1}), light("Edge", -129, 12, 2.6f, 1, 4, {1, .42f, .23f})};
        r[3].studio = 5;
        r[3].strength = .13f;
        r[3].top = {.155f, .18f, .21f};
        r[4].lights = {light("Key", -39, 15, .58f, 2.6f, 3, {1, .9f, .8f}),
            light("Rim", 93, 24, 3, 1.1f, 4, {.44f, .68f, 1}),
            light("Edge", -147, 5, 1.4f, .8f, 4, {1, .17f, .09f})};
        r[4].studio = 1;
        r[4].strength = .16f;
        r[4].top = {.12f, .165f, .23f};
        r[4].bottom = {.025f, .035f, .055f};
        r[5].lights = {
            light("Sun", 21, 14, 1.45f, 0, 0, {1, .78f, .59f}), light("Fill", -123, 15, 1.4f, 1, 4, {.68f, .8f, 1})};
        r[5].strength = .42f;
        r[5].top = {.31f, .27f, .24f};
        r[6].lights = {light("Sky", -28, 36, .56f, 4, 4, {.88f, .94f, 1})};
        r[6].studio = 4;
        r[6].strength = 1.35f;
        r[7].strength = 1;
        r[7].follow_camera = false;
        r[8].environment = false;
        r[8].lights = {light("Sun", -32, 6, 1.65f, 0, 0)};
        return value;
    }

    void orient_lighting(render::SceneLighting &lighting, const std::array<float, 3> &back) {
        if (!lighting.follow_camera) {
            return;
        }
        const int side = lighting.y_up ? 2 : 1;
        const float horizontal = lighting.y_up ? -back[2] : back[1];
        const auto angle = std::hypot(back[0], horizontal) < 1.e-5f ? 0.f : std::atan2(horizontal, back[0]);
        const float c = std::cos(angle), s = std::sin(angle) * (lighting.y_up ? -1.f : 1.f);
        auto rotate = [&](auto &v) {
            const auto x = v[0];
            v[0] = c * x - s * v[side];
            v[side] = s * x + c * v[side];
        };
        for (unsigned i = 0; i < lighting.count; ++i) {
            auto &light = lighting.lights[i];
            rotate(light.source);
            if (light.source[3] > 0) {
                rotate(light.axis_u);
                rotate(light.axis_v);
            }
        }
        lighting.follow_camera = false;
    }

    bool validate_lighting(const RigOptions &rig, diagnostics::Failure &failure) {
        const auto gain = [](float v) {
            return std::isfinite(v) && v >= 0 && v <= 10;
        };
        const auto color = [](float v) {
            return std::isfinite(v) && v >= 0 && v <= 1;
        };
        if (rig.studio < 0 || rig.studio > 5 || rig.backdrop < 0 || rig.backdrop > 2 || !gain(rig.diffuse_gain) ||
            !gain(rig.specular_gain) || !gain(rig.background_gain) || rig.hdr_path.contains('\0') ||
            rig.label.contains('\0') || !std::ranges::all_of(rig.top, color) ||
            !std::ranges::all_of(rig.bottom, color)) {
            failure = {"invalid_configuration", "Invalid preview environment"};
            return false;
        }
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
        if (lighting.rigs.size() < lighting_presets.size() || lighting.rigs.size() > 128 || lighting.preset < 0 ||
            std::size_t(lighting.preset) >= lighting.rigs.size()) {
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
        out.asset_meter = rig.auto_exposure;
        out.studio = rig.studio;
        out.y_up = y_up;
        out.follow_camera = rig.follow_camera;
        out.diffuse_gain = rig.diffuse_gain;
        out.specular_gain = rig.specular_gain;
        out.background_gain = rig.background_gain;
        out.backdrop = rig.background && rig.environment ? 0 : rig.backdrop;
        for (unsigned i = 0; i < 3; ++i) {
            out.background_top[i] = linear(rig.top[i]);
            out.background_bottom[i] = linear(rig.bottom[i]);
        }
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
