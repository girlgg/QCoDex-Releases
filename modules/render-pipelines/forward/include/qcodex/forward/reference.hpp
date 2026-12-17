#pragma once
#include <qcodex/pipeline/scene_plan.hpp>
namespace qcodex::pipeline {
    /// @brief 按当前视图写入相机、参考光、环境、材质时间和曝光，资源由调用方指定。
    bool write_reference_frame(render::PassRenderer &execution,
        render::SceneFrame &frame,
        const render::FrameSnapshot &snapshot,
        const SceneGeometry &scene_geometry,
        render::Technique technique,
        bool has_environment,
        std::uint64_t frame_ordinal,
        const std::string &lights_buffer,
        const std::string &exposure_buffer,
        diagnostics::Failure &operation_failure);
}
