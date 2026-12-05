#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/scene_plan.hpp>
#include <string_view>
namespace qcodex::preview {
    /// @brief 当前帧可直接导出、无需指定材质的场景与接收面附件名称。
    bool is_scene_capture_output(std::string_view name);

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
