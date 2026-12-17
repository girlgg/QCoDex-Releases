#pragma once
#include <qcodex/forward/model_plan.hpp>

namespace qcodex::pipeline::ff {
    /// @brief 绑定 FF 地表与模型共享的能量表、投影及局部灯资源。
    void bind_lighting(render::PassGraphics &, const SceneDraft &, bool uses_receiver, bool transmission);
    /// @brief 同一材质的投影、相机预通道和主色共用已组装的顶点输入。
    void surface_program(SceneDraft &, const materials::MaterialProgram &, render::PassGraphics &);
    /// @brief 仅为有配对照明输入的放置对象分配区域，追加计算任务并绑定区域记录。
    bool append_probe_fields(ModelDraws &,
        std::string_view shader,
        std::vector<VkDispatchIndirectCommand> &dispatches,
        diagnostics::Failure &);
    /// @brief 为一个 FF 模型视图建立帧计划。同步与异步编译共用此入口。
    bool build_frame(std::shared_ptr<const SceneGeometry> source_geometry,
        const materials::PreparedImageUploads &uploads,
        SceneView request,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe);
}
