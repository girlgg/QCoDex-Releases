#pragma once
#include <algorithm>
#include <string_view>
#include <utility>
namespace qcodex::pipeline {
    /// @brief 场景自身的天气深度原始捕获名称。
    inline constexpr std::string_view weather_depth_output = "map_weather_depth";
    inline constexpr std::string_view water_sun_moments_output = "map_water_sun_moments";
    /// @brief 标识由当前场景生成、无需材质 owner 的原始图像。
    constexpr bool scene_raw_output(std::string_view name) {
        return name == weather_depth_output || name == water_sun_moments_output;
    }
    inline std::string_view receiver_output_suffix(std::string_view name) {
        constexpr std::pair<std::string_view, std::string_view> outputs[]{
            {"receiver_source_material", "/gbuffer/receiver-source-material"},
            {"receiver_color_overlay", "/gbuffer/receiver-color-overlay"},
            {"receiver_metalness_overlay", "/gbuffer/receiver-metalness-overlay"},
            {"receiver_smoothness_overlay", "/gbuffer/receiver-smoothness-overlay"},
            {"receiver_normal_overlay", "/gbuffer/receiver-normal-overlay"},
        };
        const auto output = std::ranges::find_if(outputs, [&](const auto &entry) {
            return entry.first == name;
        });
        return output == std::end(outputs) ? std::string_view{} : output->second;
    }
    inline bool is_scene_capture_output(std::string_view name) {
        return scene_raw_output(name) || !receiver_output_suffix(name).empty();
    }

}
