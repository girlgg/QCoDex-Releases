#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/forward/scene_techniques.hpp>
namespace qcodex::pipeline {
    /// @brief 共用模型或原生场景的外观准备，检查模式由管线入口决定。
    bool forward_materials(const materials::Compiler &,
        const SceneInput &,
        materials::PreparedMaterials &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 统一投影已经核验的几何来源，保留所属管线及来源寿命。
    bool project_forward(std::shared_ptr<const Pipeline>,
        const asset::GeometryPreviewSource &,
        const materials::PreparedMaterials &,
        const render::Matrix &,
        SceneGeometry &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 准备模型网格及参考姿态；owner 非空时保留不可变来源并按需打包顶点，取消 / 失败不发布输出。 */
    bool prepare_model_geometry(const asset::ModelGeometry &,
        const materials::PreparedMaterials &,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        std::shared_ptr<const void> owner = {});
    /** @brief 按真实场景放置和材质映射准备网格，保留来源坐标；display_model 仅用于显示归一化。 */
    bool prepare_scene_geometry(const asset::SceneGeometry &,
        const materials::PreparedMaterials &,
        const render::Matrix &display_model,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        std::shared_ptr<const void> owner = {});
    /** @brief 准备提供方普通几何及可选已核验骨架；材质投影通道由提供方 / MaterialGeometry 准备。 */
    bool prepare_geometry_preview(const asset::SceneGeometry &,
        const asset::SkeletonData *,
        const materials::PreparedMaterials &,
        const render::Matrix &display_model,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        std::shared_ptr<const void> owner = {});
    /// @brief 核对程序输入是否能由内置基本体生成；缺少原生通道时返回具体原因。
    bool material_primitive_compatible(const materials::MaterialProgram &, diagnostics::Failure &);
    /** @brief 准备原有单位球 / 平面；shape 为 1 / 2，不伪造原生来源或材质附加通道。 */
    bool prepare_material_primitive(const Pipeline &pipeline,
        std::shared_ptr<const materials::Instance>,
        int shape,
        bool wire,
        SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
}
