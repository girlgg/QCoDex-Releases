#include <qcodex/asset_readers/model/assembly.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <string>

namespace qcodex::asset_readers::model {
    void append_surface_preview(asset::SourceGeometryPreview &preview,
        std::uint32_t surface,
        asset::MeshData mesh,
        std::optional<asset::DataDiagnostic> issue) {
        auto &scene = preview.scene;
        asset::GeometryUnit unit;
        unit.asset = preview.asset;
        unit.object = std::to_string(surface);
        unit.surface = surface;
        unit.capability = "geometry";
        unit.diagnostic = std::move(issue);
        if (unit.diagnostic) {
            scene.partitions.push_back(
                {localization::message("ui.RenderWorkspace.surface_unavailable", {surface}), {}});
        } else {
            scene.partitions.push_back({localization::message("ui.RenderWorkspace.surface_summary",
                                            {surface, mesh.positions.size(), mesh.triangles.size()}),
                {}});
            mesh.surface_index = surface;
            mesh.material_slot = 0;
            mesh.skin.reset();
            if (scene.material_keys.empty()) {
                scene.material_keys.emplace_back(std::nullopt);
            }
            const auto index = static_cast<std::uint32_t>(scene.meshes.size());
            constexpr asset::SceneTransform identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            unit.mesh = index;
            unit.material_slot = 0;
            unit.instance = index;
            scene.instances.push_back({index, surface, identity});
            scene.meshes.push_back(std::move(mesh));
        }
        preview.coverage.units.push_back(std::move(unit));
    }

    bool read_lods(std::span<const LodDeclaration> declarations,
        std::uint32_t material_count,
        bool contiguous,
        std::vector<asset::ModelLod> &output,
        diagnostics::Failure &failure) {
        std::vector<asset::ModelLod> candidate;
        candidate.reserve(declarations.size());
        std::uint64_t surface_total = 0;
        for (const auto &declaration : declarations) {
            if (declaration.surface_start > material_count ||
                declaration.surface_count > material_count - declaration.surface_start ||
                (contiguous && declaration.surface_start != surface_total)) {
                failure = {"invalid_content",
                    localization::message("message.models.lod_surfaces_differ_from_model_material_slots")};
                return false;
            }
            surface_total += declaration.surface_count;
            candidate.push_back({static_cast<std::uint32_t>(candidate.size()),
                declaration.surface_start,
                declaration.surface_count,
                {}});
        }
        if (contiguous && surface_total != material_count) {
            failure = {"invalid_content",
                localization::message("message.models.all_lod_surfaces_do_not_cover_model_material_slots")};
            return false;
        }
        output = std::move(candidate);
        return true;
    }

    bool append_surface(asset::ModelGeometry &candidate,
        asset::MeshData mesh,
        std::uint32_t source_surface,
        diagnostics::Failure &failure,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root) {
        const auto &lod = candidate.lods[candidate.selected_lod];
        if (source_surface >= lod.surface_count || mesh.surface_index != source_surface ||
            mesh.material_slot != lod.surface_start + source_surface ||
            mesh.material_slot >= candidate.material_keys.size()) {
            failure = {"invalid_content", localization::message("message.model.lod_surface_and_material_slot_differ")};
            return false;
        }
        if (!mesh.validate(failure)) {
            return false;
        }
        if (mesh.skin) {
            if (!candidate.skeleton) {
                failure = {"missing_dependency",
                    localization::message("message.model.skin_requires_a_verified_bind_skeleton")};
                return false;
            }
            if (!mesh.skin->validate(mesh.positions.size(), candidate.skeleton->bones.size(), failure)) {
                return false;
            }
        }
        if (coverage) {
            coverage->units.push_back({*root,
                "surface",
                "geometry",
                candidate.selected_lod,
                source_surface,
                mesh.material_slot,
                {},
                static_cast<std::uint32_t>(candidate.meshes.size()),
                {}});
        }
        candidate.meshes.push_back(std::move(mesh));
        return true;
    }

    bool publish(asset::ModelGeometry candidate,
        bool complete,
        asset::ModelGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::Validate);
        if (complete && !candidate.validate(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(candidate);
        return true;
    }
}
