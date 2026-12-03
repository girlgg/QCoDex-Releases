#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/geometry.hpp>
#include "material_configuration.hpp"
namespace qcodex::asset_readers::ff24::native {
    bool no_extra_vertex_streams(
        const asset::MeshData &, bool &operation_output, diagnostics::Failure &operation_failure);
    struct MaterialSnapshot;
    struct WorldMaterialReference;
    /// @brief 保留原生图集的两个必需声明，即使参考姿态数学分支的通道权重为零。
    bool channel_atlas_images(const MaterialSnapshot &,
        std::array<std::uint32_t, 2> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 保留 watch RTT 已启用局部分支实际读取的原始 resource38 图像。
    bool watch_rtt_image(
        const MaterialSnapshot &, std::uint32_t &operation_output, diagnostics::Failure &operation_failure);
    bool material_needs_image(const MaterialSnapshot &fields,
        std::uint32_t slot,
        bool &operation_output,
        diagnostics::Failure &operation_failure);
    /** @brief D591原文件pose按实际scene_model放置发布；失败不发布实例输入或当前native索引。 */
    bool worldd591_material_instances(const MaterialSnapshot &,
        const asset::MeshData &,
        const asset::SceneGeometry *,
        std::uint32_t mesh_index,
        std::vector<asset::MaterialInstancePreparation> &,
        diagnostics::Failure &);
    bool material_vertices(const MaterialAdmission &admission,
        const asset::MeshData &,
        material::VertexMaterialInputs &operation_output,
        diagnostics::Failure &operation_failure,
        const WorldMaterialReference *world_reference = nullptr);
} // namespace qcodex::asset_readers::ff24::native
