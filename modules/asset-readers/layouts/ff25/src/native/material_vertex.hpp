#pragma once
#include "material_layers.hpp"
#include "geometry_evidence.hpp"
#include "world_evidence.hpp"
#include "world_deformation.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/geometry.hpp>
namespace qcodex::asset_readers::ff25::native {
    namespace material_model_source {
        class ScenePoses;
    }
    /// @brief 提供方保留的模型或世界几何输入，装配时只选择其实际格式。
    using MaterialGeometrySource = std::variant<geometry::MeshSnapshot, WorldSnapshot, spline_source::Snapshot>;
    /// @brief 直接解码本提供方原始载荷，完整成功后才发布记录，不准备预览或修改来源。
    bool read_material_geometry_source(
        const asset::ProviderPayload &, MaterialGeometrySource &, diagnostics::Failure &);

    bool material_model_vertices(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &,
        const MaterialDemand &,
        std::string_view rule_id,
        const MaterialGeometrySource &source,
        const asset::MeshData &,
        std::span<const std::uint32_t> formats,
        std::uint32_t channels,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure,
        const asset::SceneGeometry *scene,
        std::uint32_t mesh_index,
        material_model_source::ScenePoses &scene_poses);
}
