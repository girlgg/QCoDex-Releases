#include <qcodex/preview/rendering.hpp>
#include "display_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <limits>
#include <chrono>
#include <map>
#include <numeric>
namespace qcodex::preview {
    template<class Source>
    static bool prepare_scene(std::shared_ptr<const Source> source,
        const materials::Compiler &compiler,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection = false) {
        QCODEX_MEASURE_SCOPE(Preview::PrepareSceneGeometry);
        const auto &scene = source->scene;
        std::shared_ptr<const asset::AppearanceData> appearance;
        if (!neutral_inspection && source->appearance) {
            appearance = {source, &*source->appearance};
        }
        qcodex::materials::PreparedMaterials read_1;
        if (neutral_inspection) {
            if (!materials::prepare_execution_materials(compiler, read_1, operation_failure, stop)) {
                return false;
            }
            material::InstanceDesc description;
            description.algorithm = "engine.geometry";
            description.program = "neutral";
            description.label = "engine.geometry";
            materials::Instance instance;
            materials::InstanceFailure failure;
            if (!compiler.instantiate(description, {}, instance, failure, stop)) {
                operation_failure = materials::instance_failure(failure);
                return false;
            }
            read_1.inspection_material = std::make_shared<const materials::Instance>(std::move(instance));
            std::vector<std::vector<materials::GeometryPlacement>> placements;
            if (!materials::scene_placements(scene, placements, operation_failure, stop)) {
                return false;
            }
            for (std::size_t index = 0; index < scene.meshes.size(); ++index) {
                materials::PreparedMeshMaterial mesh;
                mesh.mesh = static_cast<std::uint32_t>(index);
                mesh.slot = scene.meshes[index].material_slot;
                mesh.instance = read_1.inspection_material;
                mesh.placements = std::move(placements[index]);
                mesh.instance_inputs.resize(mesh.placements.size());
                read_1.meshes.push_back(std::move(mesh));
            }
        } else if (!materials::prepare_scene_materials(
                       compiler, scene, std::move(appearance), read_1, operation_failure, stop)) {
            return false;
        }
        auto prepared_materials = std::make_shared<materials::PreparedMaterials>(std::move(read_1));
        qcodex::materials::PreparedImageUploads read_2;
        if (!materials::prepare_images(*prepared_materials, source->asset.asset_id, read_2, operation_failure, stop)) {
            return false;
        }
        auto uploads = std::make_shared<materials::PreparedImageUploads>(std::move(read_2));
        const render::SpatialBounds empty{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        std::vector<render::SpatialBounds> local(scene.meshes.size(), empty), models(scene.models.size(), empty);
        const auto include = [](render::SpatialBounds &bounds, const render::SpatialBounds &value) {
            for (std::size_t a = 0; a < 3; ++a) {
                bounds.min[a] = std::min(bounds.min[a], value.min[a]);
                bounds.max[a] = std::max(bounds.max[a], value.max[a]);
            }
        };
        for (std::size_t n = 0; n < scene.meshes.size(); ++n) {
            for (std::size_t v = 0; v < scene.meshes[n].positions.size(); ++v) {
                if ((v & 4095) == 0) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                const auto &p = scene.meshes[n].positions[v];
                include(local[n], {p, p});
            }
        }
        for (std::size_t n = 0; n < scene.models.size(); ++n) {
            for (const auto &level : scene.models[n].lods) {
                for (auto mesh : level.meshes) {
                    include(models[n], local[mesh]);
                }
            }
        }
        auto world = empty;
        const auto placement_bounds = [&](const render::SpatialBounds &bounds, const render::Matrix &m) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            for (unsigned corner = 0; corner < 8; ++corner) {
                const float x = corner & 1 ? bounds.max[0] : bounds.min[0],
                            y = corner & 2 ? bounds.max[1] : bounds.min[1],
                            z = corner & 4 ? bounds.max[2] : bounds.min[2];
                render::Point3 p{};
                for (std::size_t a = 0; a < 3; ++a) {
                    p[a] = ((m[a] * x + m[4 + a] * y) + m[8 + a] * z) + m[12 + a];
                }
                include(world, {p, p});
            }
            return true;
        };
        for (const auto &placement : scene.instances) {
            if (!placement_bounds(local[placement.mesh_index], placement.transform)) {
                return false;
            }
        }
        for (const auto &placement : scene.model_instances) {
            if (!placement_bounds(models[placement.model_index], placement.transform)) {
                return false;
            }
        }
        const bool collision_only = std::is_same_v<Source, asset::SourceGeometryPreview> && scene.meshes.empty();
        const auto normalization = render::display_normalization(world);
        if (!normalization && !collision_only) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message("message.scene-preview.scene_has_no_finite_positive_display_bounds")};
            return false;
        }
        const auto display = normalization ? normalization->transform : render::identity_matrix;
        std::shared_ptr<preview::SceneGeometry> prepared;
        if constexpr (std::is_same_v<Source, asset::SourceGeometryPreview>) {
            qcodex::preview::SceneGeometry read_3;
            if (collision_only) {
                // 真正的模型网格缺失，直接准备独显用的场景及渲染基础资源。
                read_3.reference_joints = {render::identity_matrix};
                read_3.diagnostic_material = prepared_materials->diagnostic_material;
                read_3.inspection_material = prepared_materials->inspection_material;
                read_3.wire_material = prepared_materials->wire_material;
                read_3.facing_material = prepared_materials->facing_material;
            } else if (!preview::prepare_geometry_preview(scene,
                           source->skeleton ? &*source->skeleton : nullptr,
                           *prepared_materials,
                           display,
                           read_3,
                           operation_failure,
                           stop,
                           source)) {
                return false;
            }
            for (auto &mesh : read_3.meshes) {
                mesh.source = source->asset;
            }
            read_3.map_scene = std::ranges::any_of(source->coverage.units, [&](const asset::GeometryUnit &unit) {
                return unit.object == "world_surface" && unit.asset.asset_id == source->asset.asset_id;
            });
            prepare_collision_display(read_3, source->physics);
            prepared = std::make_shared<preview::SceneGeometry>(std::move(read_3));
        } else {
            qcodex::preview::SceneGeometry read_4;
            if (!preview::prepare_scene_geometry(
                    scene, *prepared_materials, display, read_4, operation_failure, stop, source)) {
                return false;
            }
            read_4.map_scene = source->map_scene;
            for (auto &mesh : read_4.meshes) {
                mesh.source = source->asset;
            }
            prepared = std::make_shared<preview::SceneGeometry>(std::move(read_4));
        }
        std::shared_ptr<const render::GeometrySummary> geometry;
        if (!summarize_geometry(*prepared, geometry, operation_failure, stop)) {
            return false;
        }
        std::size_t instances = 0;
        for (const auto &mesh : prepared->meshes) {
            instances += mesh.placements->values().size();
        }
        PreparedGeometry result;
        result.source = source;
        result.geometry = std::move(geometry);
        result.materials = std::move(prepared_materials);
        result.images = std::move(uploads);
        result.scene = std::move(prepared);
        if constexpr (std::is_same_v<Source, asset::SourceScene>) {
            result.scene_source = source;
        } else {
            result.preview_source = source;
        }
        result.statistics.vertices = result.geometry->vertex_count;
        result.statistics.triangles = result.geometry->index_count / 3;
        result.statistics.instances = instances;
        for (std::size_t n = 0; n < scene.meshes.size(); ++n) {
            const auto &mesh = scene.meshes[n];
            GeometrySlot slot{mesh.material_slot, std::uint32_t(n), source->asset.asset_id};
            if (result.materials->appearance) {
                const auto &bindings = result.materials->appearance->model_slots;
                const auto found = std::ranges::find(bindings, mesh.material_slot, &asset::ModelMaterialBinding::slot);
                if (found != bindings.end()) {
                    slot.material = found->material;
                }
            }
            slot.source_mesh = std::uint32_t(n);
            result.material_slots.push_back(std::move(slot));
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool prepare_geometry(std::shared_ptr<const asset::SourceScene> source,
        const materials::Compiler &compiler,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return prepare_scene(std::move(source), compiler, operation_output, operation_failure, stop);
    }
    bool prepare_geometry(std::shared_ptr<const asset::SourceGeometryPreview> source,
        const materials::Compiler &compiler,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection) {
        if (!source->validate(operation_failure)) {
            return false;
        }

        if (!source->scene.meshes.empty() || source->physics) {
            return prepare_scene(
                std::move(source), compiler, operation_output, operation_failure, stop, neutral_inspection);
        }
        PreparedGeometry result;
        result.source = source;
        result.preview_source = std::move(source);
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
