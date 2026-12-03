#pragma once
#include "material_demand.hpp"
#include "world_evidence.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/material/geometry.hpp>
namespace qcodex::asset_readers::ff25::native {
    bool material_world_vertices(const material_evidence::MaterialSnapshot &raw,
        const MaterialDemand &,
        std::string_view rule_id,
        const WorldSnapshot &snapshot,
        const asset::MeshData &,
        const asset::SceneGeometry *,
        std::uint32_t mesh_index,
        std::uint32_t channels,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure);
}
