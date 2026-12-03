#pragma once
#include "material_demand.hpp"
#include "geometry_evidence.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/geometry.hpp>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::asset_readers::ff25::native::material_model_source {
    /** @brief 为本次普通模型预览冻结新实例策略；不修改原生 header，也不启动 shader 准备。
     * @param[in,out] model 已正常读取的模型；只有来源索引已建立的 mesh 才携带该上下文。
     * @note 调用方必须位于 native_fields 分支之外，并且实际请求了模型渲染输入准备。
     */
    bool freeze_eye_preview_context(asset::ModelGeometry &model, diagnostics::Failure &failure);
    /// @brief 核验冻结的普通模型实例上下文；缺席表示未建立，不能从 UV 或材质默认值替代。
    bool eye_preview_context(const geometry::MeshSnapshot &, diagnostics::Failure &failure);
    /** @brief 将已证 fresh 普通模型策略和原始材质轴选择解释为四个 float4 顶点材质通道。
     * @note 原生笛卡尔 XYZ 与模型源坐标直通；索引 native_to_preview 仅表示三角形角点绕序。
     * @note 通道 0..2 为源 A/B/C 在原始顶点 N/T/B 三列矩阵中的逆基系数；通道 3 为源长度、瞳孔 override 和两个保留零。
     * 不携带原生 bank/index；仅适用于当前 MP/SP 已核的眼睛程序及普通模型请求。
     */
    bool ordinary_eye(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const geometry::MeshSnapshot &snapshot,
        const asset::MeshData &mesh,
        material::VertexMaterialInputs &output,
        MaterialError &failure);
    bool parsed_indices(const material_evidence::MaterialSnapshot &raw,
        const geometry::MeshSnapshot &snapshot,
        const asset::MeshData &,
        const geometry::ParsedIndices *&operation_output,
        MaterialError &operation_failure);
    bool primary_uv(
        material::VertexMaterialInputs &, const geometry::MeshSnapshot &, const asset::MeshData &, MaterialError &);
    bool primary_uv_source(
        const geometry::MeshSnapshot &, const geometry::ParsedIndices &, const asset::MeshData &, MaterialError &);
    /// @brief 复用已读的原始通道和索引记录，核验 primary UV / qtangent 与预览几何一致。
    bool primary_frame_source(
        const geometry::MeshSnapshot &, const geometry::ParsedIndices &, const asset::MeshData &, MaterialError &);
    bool primary_default_source(const geometry::MeshSnapshot &snapshot,
        const geometry::ParsedIndices &indices,
        const asset::MeshData &,
        MaterialError &operation_failure);
    bool coverage_alpha(const geometry::MeshSnapshot &snapshot,
        const geometry::ParsedIndices &indices,
        const asset::MeshData &,
        material::VertexColors &operation_output,
        MaterialError &operation_failure);
    /// @brief 核对实际启用且消费 UV 的层是否选择原第二套 UV 和法线基底。
    bool consumes_secondary(const MaterialDemand &, bool &consumed, MaterialError &failure);
    bool ordinal(const MaterialDemand &,
        const geometry::MeshSnapshot &snapshot,
        const geometry::ParsedIndices &indices,
        const asset::MeshData &,
        material::VertexColors,
        bool ordinal_angles,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure);
    bool validate_prepared(const material::VertexMaterialInputs &,
        const asset::MeshData &,
        std::uint32_t channels,
        MaterialError &operation_failure);
    /** @brief 在一次材质准备中复用不可变场景的摆放索引和校验结果。
     * @note 借用本次准备的场景，首次需要时分别核验均匀缩放或建立样条模型摆放索引。
     */
    class ScenePoses final {
    public:
        ScenePoses(const asset::SceneGeometry *scene, std::stop_token stop) : scene(scene), stop(stop) {}

        /// @brief 按原摆放顺序报告指定网格的首个失败，缺席也单独诊断。
        bool require_uniform(std::uint32_t mesh_index, MaterialError &failure);
        /** @brief 已冻结场景中实际使用指定样条网格的摆放。
         * @note model 借用场景，保留原摆放顺序。若存在无效模型索引，只返回该错误之前的摆放。
         */
        struct SplinePlacements {
            std::span<const asset::SceneModelInstance *const> model;
            bool direct = false;
            bool invalid_model = false;
        };
        /// @brief 获取实际摆放关系。调用方仍核验每项原来源、变换及样条配方。
        bool spline_placements(std::uint32_t mesh_index, SplinePlacements &output, MaterialError &failure);

    private:
        enum class Pose : std::uint8_t {
            unplaced,
            uniform,
            invalid_affine,
            non_uniform
        };
        struct IndexedSplinePlacements {
            std::vector<std::vector<const asset::SceneModelInstance *>> by_mesh;
            std::vector<bool> direct;
            bool invalid_model = false;
        };
        bool prepare(MaterialError &failure);

        const asset::SceneGeometry *scene;
        std::stop_token stop;
        std::optional<std::vector<Pose>> poses;
        std::optional<IndexedSplinePlacements> spline_index;
    };
    bool source_scene_coordinates(const material_evidence::MaterialSnapshot &raw,
        const asset::SceneGeometry &,
        std::uint32_t mesh_index,
        const geometry::MeshSnapshot &snapshot,
        ScenePoses &poses,
        MaterialError &operation_failure);
    bool packed_card(const materials::Declaration &contract,
        const geometry::MeshSnapshot &snapshot,
        const asset::MeshData &,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::material_model_source
