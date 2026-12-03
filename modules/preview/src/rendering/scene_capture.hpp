#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/scene_plan.hpp>
namespace qcodex::preview {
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
