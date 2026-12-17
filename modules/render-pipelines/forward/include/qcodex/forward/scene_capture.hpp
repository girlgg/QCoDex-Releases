#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/pipeline/scene_plan.hpp>
#include <string_view>
namespace qcodex::pipeline {
    /// @brief 按已有捕获请求选择场景或材质输出及其原始资源。

    bool configure_scene_capture(ScenePlan &,
        const SceneGeometry &,
        std::span<const materials::SceneMaterial>,
        const materials::PreparedImageUploads &,
        std::span<const materials::ProcessingGroup>,
        const SceneOutputSelection &,
        VkExtent2D,
        std::array<std::uint32_t, 2>,
        const std::string &sample_depth,
        diagnostics::Failure &operation_failure);
}
