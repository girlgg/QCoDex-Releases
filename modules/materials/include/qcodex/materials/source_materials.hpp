#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/materials/instance.hpp>

namespace qcodex::materials {
    /**
     * @brief 明确区分预览或来源放置的几何位置与实例索引。
     */
    struct GeometryPlacement {
        enum class Source {
            preview,
            scene,
            scene_model
        };
        Source source = Source::preview;
        std::uint32_t index = 0;
        asset::SceneTransform transform{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    };
    /// @note 材质预处理保留完整来源放置；视图独立选择 LOD 和可见 surface 范围。
    bool scene_placements(const asset::SceneGeometry &,
        std::vector<std::vector<GeometryPlacement>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /**
     * @brief 原始材质准备出的共享实例及来源输入可用状态。
     */
    struct PreparedSourceMaterial {
        std::shared_ptr<const Instance> instance;
        std::optional<asset::DataDiagnostic> diagnostic;
        bool source_prepared = false;
        material::SupportAssessment support;
    };
    /**
     * @brief 预览与问题报告共用的原生来源到本机实例准备，不执行 GPU 上传或绘制。
     * @param[in] appearance 提供方已发布的不可变外观、程序选择及图像表；本函数不解释私有载荷。
     * @param[in] index 外观中的材质索引，不是原生资源键或 mesh 槽位。
     * @param[out] output 返回 true 时有效；领域缺输入保留 diagnostic，instance 为空，不伪造实例。
     * @param[out] failure 返回 false 时的调用失败或取消；不发布本次部分结果。
     * @note 纹理 ID 引用同一 appearance 的图像表；调用方须保持其所有者，并在发布时复核来源 / lease。
     * 本步骤不证明网格、驻留资源、pass 或 GPU 就绪，几何与场景请求继续由对应准备函数核验。
     */
    bool prepare_source_material(const Compiler &compiler,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        PreparedSourceMaterial &output,
        diagnostics::Failure &failure,
        std::stop_token cancel = {});
    /**
     * @brief 原始 mesh / slot 对应的候选、实例和输入准备诊断。
     */
    struct PreparedMeshMaterial {
        std::uint32_t mesh = 0, slot = 0;
        std::optional<std::uint32_t> material;
        std::shared_ptr<const Instance> instance;
        std::optional<asset::DataDiagnostic> diagnostic;
        /// @note 来源、顶点和实例值已闭合，不代表 shader 编译、图像 resident、pass 创建或 GPU 绘制资格同时成立。
        bool inputs_prepared = false;
        /// @brief 同一材质支持结论及当前网格实际启用输入的门禁结果。
        material::SupportAssessment support;
        /// @brief 已选中的原生或预览顶点输入，别名指针保留实际提供方的所有权。
        std::shared_ptr<const asset::MaterialVertexPreparation> vertex_input;
        bool deforms_vertices = false;
        std::vector<GeometryPlacement> placements;
        std::vector<std::optional<std::uint32_t>> instance_inputs;
    };
    /**
     * @brief 保留来源外观、逐材质 / 网格结果及预览所有权的材质准备集合。
     */
    struct PreparedMaterials {
        /// @brief 明确的诊断和几何检查实例；与原生材质及支持结论分开拥有。
        std::shared_ptr<const Instance> diagnostic_material, inspection_material;
        /// @brief 明确的线框与朝向检查程序，不消费原生光学输入。
        std::shared_ptr<const Instance> wire_material, facing_material;
        std::shared_ptr<const asset::AppearanceData> appearance;
        std::vector<PreparedSourceMaterial> materials;
        std::vector<PreparedMeshMaterial> meshes;
        /// @brief 独立于网格的场景纹理，沿用相同的视图、来源校验和上传规划。
        std::vector<TextureInput> scene_textures;
        std::map<std::uint32_t, std::shared_ptr<const asset::MaterialPreview>> previews;
    };
    /** @brief 准备可共享的内置执行材质，不编译 shader，不更改原生支持结论。 */
    bool prepare_execution_materials(
        const Compiler &, PreparedMaterials &, diagnostics::Failure &, std::stop_token cancel = {});
    bool apply_material_preview(const Compiler &,
        const PreparedMaterials &,
        asset::MeshView,
        std::shared_ptr<const asset::MaterialPreview>,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    /// @note 仅消费已发布普通值；外观所有者保留不可变来源 / lease，不在此解释插件私有载荷。
    bool prepare_model_materials(const Compiler &,
        const asset::ModelGeometry &,
        std::shared_ptr<const asset::AppearanceData>,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
    bool prepare_scene_materials(const Compiler &,
        const asset::SceneGeometry &,
        std::shared_ptr<const asset::AppearanceData>,
        PreparedMaterials &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {});
} // namespace qcodex::materials
