#include <qcodex/forward/model.hpp>
#include <algorithm>
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/materials/compiler.hpp>
namespace qcodex::pipeline {
    bool forward_materials(const materials::Compiler &compiler,
        const SceneInput &input,
        materials::PreparedMaterials &prepared,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto neutral_inspection = input.neutral_inspection;
        return std::visit([&]<class Source>(const std::shared_ptr<const Source> &source) {
            std::shared_ptr<const asset::AppearanceData> appearance;
            if (!neutral_inspection && source->appearance) {
                appearance = {source, &*source->appearance};
            }
            if constexpr (std::is_same_v<Source, asset::SourceModel>) {
                return materials::prepare_model_materials(
                    compiler, source->model, std::move(appearance), prepared, operation_failure, stop);
            } else {

                const auto &scene = source->scene;
                if (neutral_inspection) {
                    if (!materials::prepare_execution_materials(compiler, prepared, operation_failure, stop)) {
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
                    prepared.inspection_material = std::make_shared<const materials::Instance>(std::move(instance));
                    std::vector<std::vector<materials::GeometryPlacement>> placements;
                    if (!materials::scene_placements(scene, placements, operation_failure, stop)) {
                        return false;
                    }
                    for (std::size_t index = 0; index < scene.meshes.size(); ++index) {
                        materials::PreparedMeshMaterial mesh;
                        mesh.mesh = static_cast<std::uint32_t>(index);
                        mesh.slot = scene.meshes.slot(index);
                        mesh.instance = prepared.inspection_material;
                        mesh.placements = std::move(placements[index]);
                        mesh.instance_inputs.resize(mesh.placements.size());
                        prepared.meshes.push_back(std::move(mesh));
                    }
                } else if (!materials::prepare_scene_materials(
                               compiler, scene, std::move(appearance), prepared, operation_failure, stop)) {
                    return false;
                }

                return true;
            }
        }, input.source);
    }
    bool project_forward(std::shared_ptr<const Pipeline> owner,
        const asset::GeometryPreviewSource &input,
        const materials::PreparedMaterials &materials,
        const render::Matrix &display,
        SceneGeometry &output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return std::visit([&]<class Source>(const std::shared_ptr<const Source> &source) {
            SceneGeometry result;
            if constexpr (std::is_same_v<Source, asset::SourceModel>) {
                if (!prepare_model_geometry(source->model, materials, result, operation_failure, stop, source)) {
                    return false;
                }
                prepare_collision_display(result, source->physics);
            } else if constexpr (std::is_same_v<Source, asset::SourceGeometryPreview>) {
                const auto &scene = source->scene;
                const bool collision_only = scene.meshes.empty();
                if (collision_only) {
                    // 真正的模型网格缺失，直接准备独显用的场景及渲染基础资源。
                    result.reference_joints = {render::identity_matrix};
                    result.diagnostic_material = materials.diagnostic_material;
                    result.inspection_material = materials.inspection_material;
                    result.wire_material = materials.wire_material;
                    result.facing_material = materials.facing_material;
                } else if (!prepare_geometry_preview(scene,
                               source->skeleton ? &*source->skeleton : nullptr,
                               materials,
                               display,
                               result,
                               operation_failure,
                               stop,
                               source)) {
                    return false;
                }
                result.map_scene = std::ranges::any_of(source->coverage.units, [&](const asset::GeometryUnit &unit) {
                    return unit.object == "world_surface" && unit.asset.asset_id == source->asset.asset_id;
                });
                prepare_collision_display(result, source->physics);
            } else {
                const auto &scene = source->scene;
                if (!prepare_scene_geometry(scene, materials, display, result, operation_failure, stop, source)) {
                    return false;
                }
                result.map_scene = source->map_scene;
            }

            for (auto &mesh : result.meshes) {
                mesh.source = source->asset;
            }
            const auto &id = source->identity;
            if constexpr (std::is_base_of_v<asset::GeometryOrigin, Source>) {
                result.installation_candidate = source->installation_candidate;
                result.effective_changelist = source->effective_changelist;
            }
            result.model_format = id.provider_id + "/" + id.family_id + "/" + id.format_version;
            result.pipeline = owner;
            output = std::move(result);
            return true;
        }, input);
    }
}
