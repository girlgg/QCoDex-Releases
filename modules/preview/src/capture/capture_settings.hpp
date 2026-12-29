#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/material/instance.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/scene_data.hpp>
#include "vector.hpp"
#include <qcodex/preview/capture_settings.hpp>
#include <qcodex/render/environment_input.hpp>
#include <qcodex/preview/rendering.hpp>
#include <filesystem>
namespace qcodex::preview {
    /// @brief 捕获和离线渲染复用视口的场景光照规则，允许显式诊断灯组。
    render::SceneLighting capture_lighting(const pipeline::SceneGeometry &, const CaptureSettings &, std::uint32_t row);
    /** @brief 解析显式观察方向及来源坐标缺省值，并校验实际方向组合。 */
    bool capture_camera_directions(const CaptureSettings &,
        asset::SourceUpAxis,
        std::array<float, 3> &eye,
        std::array<float, 3> &up,
        diagnostics::Failure &);
    /** @brief 以完整显示边界及已核验单位准备观察裁剪；显式尺度只可补充未知旧归档。 */
    bool capture_clipping(const CaptureSettings &,
        const pipeline::SceneGeometry &,
        const render::GeometrySummary &,
        const std::array<float, 3> &eye,
        render::CameraClipping &,
        diagnostics::Failure &);
    bool prepare_capture_environment(const CaptureSettings &,
        std::shared_ptr<memory::Budget>,
        render::SceneLighting &,
        render::EnvironmentInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool prepare_authored_geometry(const material::InstanceDesc &,
        int,
        const CaptureSettings &,
        const pipeline::Pipeline &,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::preview
