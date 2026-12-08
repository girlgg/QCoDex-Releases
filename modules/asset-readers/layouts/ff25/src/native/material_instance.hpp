#pragma once
#include "material_evidence.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/scene.hpp>
#include <map>
#include <span>
#include <stop_token>
namespace qcodex::asset_readers::ff25::native {
    // Request-local source preparation. Receipts are reused only while the same
    // immutable scene/mesh values are alive, never across source generations.
    class MaterialInstanceReader final {
    public:
        MaterialInstanceReader(
            std::span<const asset::MeshData> meshes, const asset::SceneGeometry *scene, std::stop_token stop)
            : meshes(meshes), scene(scene), stop(stop) {}
        bool initialize(diagnostics::Failure &operation_failure);
        bool prepare(const material_evidence::MaterialSnapshot &raw,
            const materials::Declaration &contract,
            std::uint32_t mesh_index,
            std::uint32_t requested,
            std::shared_ptr<const asset::MaterialInstancePreparations> &operation_output,
            diagnostics::Failure &operation_failure);

    private:
        struct MeshSource {
            std::uint64_t model_key = 0;
            std::uint32_t lod = 0;
            std::optional<asset::DataDiagnostic> diagnostic;
        };
        struct PlacementSource {
            std::uint64_t model_key = 0;
            material::InstanceMaterialInputs inputs;
            std::optional<asset::DataDiagnostic> diagnostic;
        };
        const MeshSource &mesh_source(std::uint32_t);
        const PlacementSource &placement_source(std::uint32_t);
        std::span<const asset::MeshData> meshes;
        const asset::SceneGeometry *scene;
        std::stop_token stop;
        std::vector<std::vector<std::uint32_t>> models_by_mesh, placements_by_model;
        std::map<std::uint32_t, MeshSource> mesh_sources;
        std::map<std::uint32_t, PlacementSource> placement_sources;
        /// @brief 在网格的实际模型键和 LOD 通过核验后，按模型及其原生键共享放置输入。
        std::map<std::pair<std::uint32_t, std::uint64_t>, std::shared_ptr<const asset::MaterialInstancePreparations>>
            prepared_placements;
    };
} // namespace qcodex::asset_readers::ff25::native
