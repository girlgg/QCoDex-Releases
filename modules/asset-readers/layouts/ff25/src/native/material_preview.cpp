#include <qcodex/localization/message.hpp>
#include "material_preview.hpp"
#include "material_source.hpp"
#include "material_vertex.hpp"
#include "material_instance.hpp"
#include "material_model_source.hpp"
#include "material_images.hpp"
#include "geometry.hpp"
#include "world_source.hpp"
#include <cmath>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        /// @brief 从真实网格核对绘制参考请求，供原网格重准备使用。
        bool resolve_geometry_draw_request(const asset::AppearanceData &appearance,
            std::uint32_t index,
            const material_evidence::MaterialSnapshot &raw,
            const material::InstanceDesc &authored,
            std::span<const asset::MeshData> meshes,
            const asset::SceneGeometry *scene,
            material_evidence::PreviewDrawRequest &draw_request,
            MaterialError &operation_failure) {
            // World 只沿已冻结的独立参考策略和实际 World 负载恢复；旧快照不借用 model 权限。
            bool model_mesh = false;
            bool world_mesh = false;
            bool spline_mesh = false;
            const bool source_eye = authored.algorithm == "material.eye" && authored.program == "current_direct";
            if (scene && raw.preview_request && is_reference_world_spline_draw_request(*raw.preview_request)) {
                if (!raw.spline_reference ||
                    raw.spline_reference->policy != "ff25.qcodex.file-spline-frame-reference/1") {
                    operation_failure = diagnostics::Failure{
                        "native_draw_request_unavailable", "Missing actual World spline reference material context"};
                    return false;
                }
                for (const auto &binding : appearance.model_slots) {
                    if (binding.material != index) {
                        continue;
                    }
                    for (const auto &mesh : meshes) {
                        if (mesh.material_slot != binding.slot) {
                            continue;
                        }
                        spline_source::Snapshot snapshot;
                        diagnostics::Failure mesh_failure;
                        if (!spline_source::read(mesh.payload, snapshot, mesh_failure)) {
                            operation_failure = mesh_failure;
                            return false;
                        }
                        if (!snapshot.material_reference ||
                            snapshot.material_reference->world != raw.spline_reference->world ||
                            snapshot.material_reference->policy != raw.spline_reference->policy ||
                            snapshot.material_reference->preview_slot != binding.slot) {
                            operation_failure = diagnostics::Failure{
                                "source_changed", "Retained spline geometry and material reference contexts differ"};
                            return false;
                        }
                        spline_mesh = true;
                    }
                }
            } else if (scene && raw.preview_request && is_reference_world_surface_draw_request(*raw.preview_request)) {
                for (const auto &binding : appearance.model_slots) {
                    if (binding.material != index) {
                        continue;
                    }
                    for (const auto &mesh : meshes) {
                        if (mesh.material_slot != binding.slot) {
                            continue;
                        }
                        WorldSnapshot snapshot;
                        diagnostics::Failure mesh_failure;
                        if (!read_world_snapshot(mesh.payload, snapshot, mesh_failure) ||
                            !validate_world_mesh(snapshot, mesh, mesh_failure)) {
                            operation_failure = mesh_failure;
                            return false;
                        }
                        world_mesh = true;
                    }
                }
            } else if (!scene) {
                for (const auto &binding : appearance.model_slots) {
                    if (binding.material != index) {
                        continue;
                    }
                    for (const auto &mesh : meshes) {
                        if (mesh.material_slot != binding.slot) {
                            continue;
                        }
                        if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff25.mesh" ||
                            mesh.payload.version != 1) {
                            operation_failure = diagnostics::Failure{"native_draw_request_unavailable",
                                "Preview geometry is outside the ordinary FF25 model mesh policy"};
                            return false;
                        }
                        if (!model_mesh || source_eye) {
                            geometry::MeshSnapshot snapshot;
                            diagnostics::Failure mesh_failure;
                            if (!geometry::read_mesh_snapshot(mesh.payload, snapshot, mesh_failure)) {
                                operation_failure = mesh_failure;
                                return false;
                            }
                            if (source_eye && !material_model_source::eye_preview_context(snapshot, mesh_failure)) {
                                operation_failure = mesh_failure;
                                return false;
                            }
                            model_mesh = true;
                        }
                    }
                }
            }
            if (!model_mesh && !world_mesh && !spline_mesh) {
                operation_failure = diagnostics::Failure{"native_draw_request_unavailable",
                    "No matching declared FF25 model or reference-world mesh request context is available"};
                return false;
            }
            draw_request = spline_mesh ? reference_world_spline_draw_request()
                : world_mesh           ? reference_world_surface_draw_request()
                                       : ordinary_model_draw_request();
            if (raw.preview_request && raw.preview_request->camo_reference_policy) {
                // 普通几何请求仍由上面的真实网格核验重建；独立材质参考选择只沿已冻结来源保留。
                // 旧快照缺席时不补策略，也不由该字段改写实际 phase、bank 或技术请求。
                if (*raw.preview_request->camo_reference_policy != "ff25.qcodex.null-material-context-reference/1") {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", "Unsupported retained FF25 Camo reference material policy"};
                    return false;
                }
                draw_request.camo_reference_policy = raw.preview_request->camo_reference_policy;
            }
            if (raw.preview_request && raw.preview_request->reference_emission) {
                // 两个工作台倍率独立核验后沿来源保留；不据此复制原生帧值或整份请求。
                const auto &emission = *raw.preview_request->reference_emission;
                if (!is_ordinary_model_draw_request(draw_request) ||
                    draw_request.material_policy != "ff25.qcodex.source-local-material/1" ||
                    emission.policy != "ff25.qcodex.reference-emission-gains/1" ||
                    !std::isfinite(emission.frame_scale) || emission.frame_scale < 0 ||
                    !std::isfinite(emission.emission_scale) || emission.emission_scale < 0) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", "Unsupported retained FF25 workbench reference emission gains"};
                    return false;
                }
                draw_request.reference_emission = emission;
            }
            if (raw.preview_request && raw.preview_request->optical_reference) {
                const auto &reference = *raw.preview_request->optical_reference;
                if (!is_ordinary_model_draw_request(draw_request) ||
                    draw_request.material_policy != "ff25.qcodex.source-local-material/1" ||
                    !valid_optical_reference(reference)) {
                    operation_failure = diagnostics::Failure{
                        "invalid_content", "Unsupported retained FF25 workbench optical reference"};
                    return false;
                }
                draw_request.optical_reference = reference;
            }
            return true;
        }
    } // namespace

    bool prepare_material_preview(const asset::SourceReceipt &receipt,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreviewPurpose purpose,
        std::span<const asset::MeshData> meshes,
        const asset::SceneGeometry *scene,
        const material::IProgramInputsResolver &programs,
        asset::MaterialPreview &operation_output,
        MaterialError &operation_failure,
        std::stop_token stop) {

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (index >= appearance.materials.size()) {
            operation_failure = diagnostics::Failure{"invalid_content", "Material preview index is out of range"};
            return false;
        }
        const auto &source = appearance.materials[index];
        material_evidence::MaterialSnapshot raw;
        if (diagnostics::Failure raw_failure; !material_evidence::read(source.payload, raw, raw_failure)) {
            operation_failure = raw_failure;
            return false;
        }
        if (!source.adaptation || source.adaptation->selected >= source.adaptation->candidates.size()) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.source.preview_has_no_selected_source")};
            return false;
        }
        const auto &selected = source.adaptation->candidates[source.adaptation->selected];
        if (!selected.instance || selected.source_preparation != asset::MaterialSourcePreparation::ready) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.material-preview.selected_preview_source_was_not_prepared")};
            return false;
        }
        const auto &baseline = *selected.instance;
        if (authored.algorithm != baseline.algorithm || authored.program != baseline.program) {
            operation_failure = diagnostics::Failure{"material_config_invalid",
                qcodex::localization::message("message.material-preview.preview_changed_the_source_mother_program")};
            return false;
        }
        qcodex::material::ProgramInputSelection selection;
        if (diagnostics::Failure selection_failure;
            !programs.select_provider_inputs(authored, selection, selection_failure, "ff25.material")) {
            operation_failure = selection_failure;
            return false;
        }
        material_evidence::PreviewDrawRequest geometry_request;
        const bool for_geometry = purpose == asset::MaterialPreviewPurpose::geometry;
        if (for_geometry &&
            !resolve_geometry_draw_request(
                appearance, index, raw, authored, meshes, scene, geometry_request, operation_failure)) {
            return false;
        }
        asset::MaterialPreview result;
        result.material = index;
        material::InstanceDesc read_1;
        if (!prepare_material_source(source,
                selected.technique,
                authored,
                selection,
                appearance.images,
                programs,
                true,
                read_1,
                operation_failure,
                for_geometry ? &geometry_request : nullptr)) {
            return false;
        }
        result.instance = std::move(read_1);
        if (!result.instance.source_record || result.instance.source_record->identity.format != receipt.identity ||
            result.instance.source_record->identity.adapter_revision != receipt.adapter_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.material-preview.preview_source_record_belongs_to_a_different_receipt")};
            return false;
        }
        if (result.instance.params != authored.params || result.instance.textures != authored.textures) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-preview.preview_source_projection_differs_from_its_authored_inputs")};
            return false;
        }
        const auto packet = MaterialPacket::program_inputs(raw, appearance.images.size());
        MaterialDemand demand(raw, packet);
        if (!demand.initialize(selection.inputs, operation_failure)) {
            return false;
        }
        const NativeMaterialBindings bindings{result.instance.textures, result.instance.params};
        if (!validate_material_data_tables(demand.contract(), bindings, appearance.images, operation_failure)) {
            return false;
        }
        if (!for_geometry) {
            operation_output = std::move(result);
            return true;
        }
        qcodex::material::ProgramInputSelection baseline_selection;
        if (diagnostics::Failure baseline_selection_failure; !programs.select_provider_inputs(
                baseline, baseline_selection, baseline_selection_failure, "ff25.material")) {
            operation_failure = baseline_selection_failure;
            return false;
        }
        material::GeometryRequirements requirements;
        diagnostics::Failure requirements_failure;
        if (!programs.geometry_requirements(result.instance, requirements, requirements_failure)) {
            operation_failure = requirements_failure;
            return false;
        }
        const auto vertex_channels = requirements.vertex_channels;
        const auto instance_channels = requirements.instance_channels;
        std::vector<std::uint32_t> formats;
        for (const auto &image : appearance.images) {
            formats.push_back(image.description.dxgi_format);
        }
        material_model_source::ScenePoses scene_poses(scene, stop);
        std::optional<MaterialInstanceReader> instances;
        for (const auto &binding : appearance.model_slots) {
            if (binding.material == index) {
                for (std::size_t mesh_index = 0; mesh_index < meshes.size(); ++mesh_index) {
                    if (meshes[mesh_index].material_slot == binding.slot) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        asset::MaterialVertexPreparation vertex;
                        vertex.mesh_index = static_cast<std::uint32_t>(mesh_index);
                        vertex.algorithm = authored.algorithm;
                        vertex.program = authored.program;
                        vertex.variant = selection.variant;
                        vertex.rule_id = authored.matched ? authored.matched->rule_id : "";
                        vertex.instance_channels = instance_channels;
                        vertex.selected = true;
                        if (MaterialError attempt_material_1_failure; ![&]() -> bool {
                            const auto &mesh = meshes[mesh_index];
                            MaterialGeometrySource snapshot;
                            if (diagnostics::Failure source_failure;
                                !read_material_geometry_source(mesh.payload, snapshot, source_failure)) {
                                attempt_material_1_failure = source_failure;
                                return false;
                            }
                            material::VertexMaterialInputs inputs;
                            qcodex::asset_readers::ff25::native::MaterialError inputs_failure;
                            if (!material_model_vertices(raw,
                                    packet,
                                    demand,
                                    vertex.rule_id,
                                    snapshot,
                                    mesh,
                                    formats,
                                    vertex_channels,
                                    inputs,
                                    inputs_failure,
                                    scene,
                                    vertex.mesh_index,
                                    scene_poses)) {
                                attempt_material_1_failure = inputs_failure;
                                return false;
                            }
                            // This exact original image-preparation failure refers to immutable
                            // source images, not an editable value or SourceParsed authority.
                            for (const auto &old : binding.vertex_candidates) {
                                if (selection == baseline_selection && old.mesh_index == mesh_index && old.selected &&
                                    old.diagnostic && old.diagnostic->code == "required_input_missing" &&
                                    old.diagnostic->message ==
                                        qcodex::localization::message(
                                            "message.material-preview.source_bound_material_images_are_unavailable")) {
                                    attempt_material_1_failure =
                                        diagnostics::Failure{old.diagnostic->code, old.diagnostic->message};
                                    return false;
                                }
                            }
                            vertex.inputs = std::move(inputs);
                            if (instance_channels) {
                                if (!instances) {
                                    MaterialInstanceReader reader(meshes, scene, stop);
                                    diagnostics::Failure reader_failure;
                                    if (!reader.initialize(reader_failure)) {
                                        attempt_material_1_failure = reader_failure;
                                        return false;
                                    }
                                    instances.emplace(std::move(reader));
                                }
                                std::vector<asset::MaterialInstancePreparation> prepared_instances;
                                diagnostics::Failure prepared_instances_failure;
                                if (!instances->prepare(raw,
                                        demand.contract(),
                                        vertex.mesh_index,
                                        instance_channels,
                                        prepared_instances,
                                        prepared_instances_failure)) {
                                    attempt_material_1_failure = prepared_instances_failure;
                                    return false;
                                }
                                vertex.instances = std::move(prepared_instances);
                            }
                            return true;
                        }()) {
                            if (const auto *source_failure =
                                    std::get_if<diagnostics::Failure>(&attempt_material_1_failure)) {
                                const auto &e = *source_failure;
                                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                    operation_failure = MaterialError(e);
                                    return false;
                                }
                                vertex.inputs.reset();
                                vertex.instances.clear();
                                vertex.diagnostic = asset::DataDiagnostic{e.code, e.message};
                            } else if (const auto *input_failure =
                                           std::get_if<MaterialInputError>(&attempt_material_1_failure)) {
                                const auto &e = *input_failure;
                                vertex.inputs.reset();
                                vertex.instances.clear();
                                vertex.diagnostic =
                                    asset::DataDiagnostic{"semantic_unknown", e.operation + ": " + e.detail};
                            } else {
                                operation_failure = attempt_material_1_failure;
                                return false;
                            }
                        }

                        result.vertices.push_back(std::move(vertex));
                    }
                }
            }
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
