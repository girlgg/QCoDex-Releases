#pragma once
#include <array>
#include <optional>
#include <string>
#include <string_view>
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
        /// @brief 保存的名称、外部 HDR 文件路径和内置环境序号。非空路径优先。
        std::string label, hdr_path;
        int studio = 0, backdrop = 0;
        bool follow_camera = false, auto_exposure = false;
        float diffuse_gain = 1, specular_gain = 1, background_gain = 1;
        /// @brief 背景色按 sRGB 编辑，上传时转为线性。
        std::array<float, 3> top{.235f, .25f, .28f}, bottom{.072f, .08f, .1f};
        bool operator==(const RigOptions &) const = default;
    };
    /**
     * @brief 可选灯光预设及其完整 rig 配置。
     */
    struct LightingOptions {
        std::vector<RigOptions> rigs;
        int preset = 0;
        bool operator==(const LightingOptions &) const = default;
    };
    inline constexpr std::array<std::string_view, 9> lighting_presets{
        "portrait", "neutral", "silver", "cinematic", "night", "dawn", "overcast", "hdri", "single"};
    /// @brief 返回九套固定预设；角度为度，颜色为 sRGB，距离和面积轴沿用场景单位。
    LightingOptions default_lighting();
    /// @brief 将灯架绕场景上轴对准相机方位。只作用于本帧副本，不积累旋转。
    void orient_lighting(render::SceneLighting &, const std::array<float, 3> &back);
    /// @brief 校验有限数、正尺寸、至多 64 个存储光源及 Render 支持的启用光源数；不删除禁用内容。
    bool validate_lighting(const RigOptions &, diagnostics::Failure &);
    /// @brief 校验选中预设及全部 rig；失败不改变输入。
    bool validate_lighting(const LightingOptions &, diagnostics::Failure &);
    /// @brief 将工作台灯组旋转到已知来源竖直方向，环境旋转由度转弧度，输出只在成功时更新。
    bool prepare_lighting(const RigOptions &, bool y_up, render::SceneLighting &, diagnostics::Failure &);
}
