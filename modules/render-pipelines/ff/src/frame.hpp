#pragma once
#include <qcodex/forward/model_plan.hpp>

namespace qcodex::pipeline::ff {
    /// @brief 绑定 FF 地表与模型共享的能量表、投影及局部灯资源。
    void bind_lighting(render::PassGraphics &, const SceneDraft &, bool uses_receiver, bool transmission);
    /// @brief 在已组装表面上生成帧入口。模型粒子主色按子面许可扩展实例输入。
    void surface_program(
        SceneDraft &, const materials::MaterialProgram &, render::PassGraphics &, bool model_particle = false);
    struct QuadDraws;
    /// @brief 让放置对象与动态粒子共享同一场景分区的探针输入。
    bool append_probe_fields(ModelDraws &,
        const QuadDraws &,
        std::string_view shader,
        std::vector<VkDispatchIndirectCommand> &dispatches,
        diagnostics::Failure &);
    /// @brief FF 帧算法基准。具体渲染器只覆盖已核实的差异，不改变资产解析。
    struct FastfileRenderer {
        bool linear_probes = false;
        bool legacy_shading = false;
        bool local_media = false;
        bool map_sdr = false;
        bool contact_shadows = true;
        /// @brief 同步与异步编译共用的 FF 帧计划。
        bool build_frame(std::shared_ptr<const SceneGeometry> source_geometry,
            const materials::PreparedImageUploads &uploads,
            SceneView request,
            std::string prefix,
            SceneDraft &draft,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            std::shared_ptr<const SceneGeometryRecipe> recipe) const;
    };
    /// @brief 返回已由 FF 入口核验的具体渲染器，引用寿命覆盖所有帧。
    const FastfileRenderer &renderer(const SceneView &);
}
