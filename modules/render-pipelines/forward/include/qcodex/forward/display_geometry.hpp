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
        /// @brief 实际上传的顶点步长，检查与着色共用同一布局。
        std::vector<std::uint32_t> vertex_strides;
        std::uint32_t sphere_indices = 0, bone_indices = 0;
    };
    /// @brief 将顶点输入 0 对齐到实际上传布局，保留实例与材质输入。
    void apply_vertex_stride(render::GraphicsState &, std::uint32_t stride);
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
