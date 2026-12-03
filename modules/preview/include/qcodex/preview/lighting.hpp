#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>
#include <qcodex/render/lighting.hpp>
#include <qcodex/diagnostics/failure.hpp>

namespace qcodex::preview {
    /// @brief 每个 rig 可保留的启用与禁用灯光总数；启用容量另外由 Render 的 max_scene_lights 决定。
    inline constexpr std::size_t max_stored_lights = 64;
    /**
     * @brief 显式光源参数；azimuth/elevation 为角度，强度与尺寸按渲染声明解释。
     */
    struct LightOptions {
        std::string name;
        bool enabled = true, area = false;
        /// @brief Z 向上；方位角从 +X 朝 +Y 计度，仰角朝 +Z；面积尺寸为完整轴长，distance 为中心距。
        float azimuth = -55, elevation = 40, intensity = 3, distance = 3, width = 3, height = 3;
        /// @brief sRGB 颜色，转换到线性空间后乘 intensity。
        std::array<float, 3> color{1, 1, 1};
        bool operator==(const LightOptions &) const = default;
    };
    /**
     * @brief 一组灯光、曝光与环境参数。
     */
    struct RigOptions {
        std::vector<LightOptions> lights;
        /// @brief exposure 为 EV，angle 为环境旋转角度，strength 为环境线性强度倍率。
        float exposure = 0, angle = 0, strength = 1;
        bool environment = false, background = false;
        bool operator==(const RigOptions &) const = default;
    };
    /**
     * @brief 可选灯光预设及其完整 rig 配置。
     */
    struct LightingOptions {
        std::array<RigOptions, 7> rigs;
        int preset = 0;
        bool operator==(const LightingOptions &) const = default;
    };
    /// @brief 返回七套固定预设；角度为度，颜色为 sRGB，距离和面积轴沿用场景单位。
    LightingOptions default_lighting();
    /// @brief 校验有限数、正尺寸、至多 64 个存储光源及 Render 支持的启用光源数；不删除禁用内容。
    bool validate_lighting(const RigOptions &, diagnostics::Failure &);
    /// @brief 校验选中预设及全部 rig；失败不改变输入。
    bool validate_lighting(const LightingOptions &, diagnostics::Failure &);
    /// @brief 将工作台灯组旋转到已知来源竖直方向，环境旋转由度转弧度，输出只在成功时更新。
    bool prepare_lighting(const RigOptions &, bool y_up, render::SceneLighting &, diagnostics::Failure &);
    /// @brief 在有已准备的地图主光时更新帧光源数组，保留曝光及环境设置。
    bool apply_map_directional_light(const std::optional<render::SceneLight> &, render::SceneLighting &);
}
