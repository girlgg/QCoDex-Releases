#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <map>

namespace qcodex::pipeline {
    void prepare_collision_display(SceneGeometry &, std::shared_ptr<const asset::ModelPhysics>);
    bool prepare_skeleton_display(const asset::SkeletonData &,
        SkeletonDisplay &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    struct DisplayGeometry {
        std::vector<std::uint32_t> samples;
        std::uint32_t sphere_indices = 0, bone_indices = 0;
    };
    bool prepare_display_geometry(render::PassPlan &,
        const SceneGeometry &,
        const std::string &prefix,
        DisplayGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool append_display_passes(render::PassPlan &,
        const SceneGeometry &,
        const DisplayGeometry &,
        const std::map<const render::InstanceSet *, std::string> &instance_buffers,
        const std::string &prefix,
        VkExtent2D,
        VkSampleCountFlagBits,
        VkFormat depth_format,
        bool stencil,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::pipeline
