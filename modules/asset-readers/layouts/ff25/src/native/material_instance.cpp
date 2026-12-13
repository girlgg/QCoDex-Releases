#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Selected-instance equivalence is checked during source adaptation.
#include "material_instance.hpp"
#include "instance_pose.hpp"
#include "geometry.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <format>
namespace qcodex::asset_readers::ff25::native {
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_content", message};
        }

        std::shared_ptr<const asset::MaterialInstancePreparations> failed(
            const char *code, localization::Text message) {
            asset::MaterialInstancePreparation out;
            out.diagnostic = asset::DataDiagnostic{code, message};
            asset::MaterialInstancePreparations rows;
            rows.push_back(std::move(out));
            return std::make_shared<const asset::MaterialInstancePreparations>(std::move(rows));
        }
    } // namespace

    bool MaterialInstanceReader::initialize(diagnostics::Failure &operation_failure) {

        if (!this->scene) {
            return true;
        }
        models_by_mesh.resize(this->meshes.size());
        placements_by_model.resize(this->scene->models.size());
        for (std::size_t model = 0; model < this->scene->models.size(); ++model) {
            for (const auto &lod : this->scene->models[model].lods) {
                for (const auto mesh : lod.meshes) {
                    if (mesh < this->meshes.size()) {
                        if ((this->stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        auto &owners = models_by_mesh[mesh];
                        const auto index = static_cast<std::uint32_t>(model);
                        if (std::ranges::find(owners, index) == owners.end()) {
                            owners.push_back(index);
                        }
                    }
                }
            }
        }
        for (std::size_t index = 0; index < this->scene->model_instances.size(); ++index) {
            if ((this->stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto model = this->scene->model_instances[index].model_index;
            if (model < placements_by_model.size()) {
                placements_by_model[model].push_back(static_cast<std::uint32_t>(index));
            }
        }
        return true;
    }

    const MaterialInstanceReader::MeshSource &MaterialInstanceReader::mesh_source(std::uint32_t index) {
        if (const auto found = mesh_sources.find(index); found != mesh_sources.end()) {
            return found->second;
        }
        MeshSource source;
        if (diagnostics::Failure observed_failure; ![&]() {
            if (index >= meshes.size()) {
                observed_failure =
                    invalid(localization::message("message.material-instance.placement_mesh_is_outside_scene"));
                return false;
            }
            const auto &mesh = meshes[index];
            geometry::MeshSnapshot snapshot;
            if (!geometry::read_mesh_snapshot(mesh.payload, snapshot, observed_failure)) {
                return false;
            }
            const auto *indices = std::get_if<geometry::ParsedIndices>(&snapshot.native_indices);
            if (!indices || indices->state != "source_parsed") {
                observed_failure = {"semantic_unknown",
                    localization::message("message.material-instance.selected_placement_mesh_source_is_unresolved")};
                return false;
            }
            if (!geometry::validate_source_indices(*indices, mesh, observed_failure)) {
                return false;
            }
            const auto &origin = indices->origin;
            const auto &identity = origin.identity;
            const auto descriptor = fastfile::source_description();
            if (identity.provider != descriptor.identity.provider_id ||
                identity.family != descriptor.identity.family_id ||
                identity.format_version != descriptor.identity.format_version ||
                identity.adapter_revision != descriptor.adapter_revision) {
                observed_failure =
                    invalid(localization::message("message.material-instance.placement_mesh_source_identity_differs"));
                return false;
            }
            if (origin.lod > UINT32_MAX) {
                observed_failure = {"invalid_content", "Native placement mesh LOD exceeds uint32 range"};
                return false;
            }
            source.model_key = origin.model_key;
            source.lod = static_cast<std::uint32_t>(origin.lod);
            return true;
        }()) {
            source.diagnostic = asset::DataDiagnostic{observed_failure.code, observed_failure.message};
        }
        return mesh_sources.emplace(index, std::move(source)).first->second;
    }
    const MaterialInstanceReader::PlacementSource &MaterialInstanceReader::placement_source(std::uint32_t index) {
        if (const auto found = placement_sources.find(index); found != placement_sources.end()) {
            return found->second;
        }
        PlacementSource source;
        if (diagnostics::Failure observed_failure; ![&]() -> bool {
            if (!this->scene || index >= this->scene->model_instances.size()) {
                observed_failure = invalid(
                    qcodex::localization::message("message.material-instance.placement_index_is_outside_scene"));
                return bool(false);
            }
            const auto &placement = this->scene->model_instances[index];
            if (placement.payload.provider_id == "native" && placement.payload.format == "ff25.clutter_placement" &&
                placement.payload.version == 1) {
                observed_failure = {
                    "semantic_unknown", "Clutter file density candidates do not retain native frame material inputs"};
                return false;
            }
            if (placement.model_index >= this->scene->models.size()) {
                observed_failure = invalid(
                    qcodex::localization::message("message.material-instance.placement_model_is_outside_scene"));
                return bool(false);
            }
            if (placement.payload.provider_id.empty() && placement.payload.format.empty() &&
                !placement.payload.version && placement.payload.bytes.empty()) {
                observed_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.material-instance.native_placement_source_not_retained")};
                return bool(false);
            }
            instance_pose::PlacementSnapshot native;
            instance_pose::PoseCoordinates coordinates;
            if (!instance_pose::read_placement(placement.payload, native, observed_failure, &coordinates)) {
                return false;
            }
            const auto description = fastfile::source_description();
            if (native.identity.provider != description.identity.provider_id ||
                native.identity.family != description.identity.family_id ||
                native.identity.format_version != description.identity.format_version ||
                native.identity.adapter_revision != description.adapter_revision ||
                this->scene->logical_key != std::format("{:016x}", native.world_key)) {
                observed_failure = invalid(localization::message(
                    "message.material-instance.native_placement_identity_or_world_source_differs"));
                return false;
            }
            source.model_key = native.model_key;
            const fastfile::ByteSpan pose(native.pose.bytes.data(), native.pose.bytes.size());
            std::optional<asset::SceneTransform> current;
            diagnostics::Failure current_failure;
            if (!instance_pose::transform(pose, coordinates, current, current_failure)) {
                observed_failure = current_failure;
                return bool(false);
            }
            if (!current) {
                observed_failure = invalid(qcodex::localization::message(
                    "message.material-instance.zero_scale_placement_has_no_render_output"));
                return bool(false);
            }
            for (std::size_t lane = 0; lane < current->size(); ++lane) {
                if (std::bit_cast<std::uint32_t>((*current)[lane]) !=
                    std::bit_cast<std::uint32_t>(placement.transform[lane])) {
                    observed_failure = invalid(qcodex::localization::message(
                        "message.material-instance.placement_transform_differs_from_retained_source"));
                    return bool(false);
                }
            }
            std::array<asset::Vec4, 4> basis;
            diagnostics::Failure basis_failure;
            if (!instance_pose::source_basis(pose, coordinates, basis, basis_failure)) {
                observed_failure = basis_failure;
                return bool(false);
            }
            source.inputs.values.assign(basis.begin(), basis.end());
            if (diagnostics::Failure validation_failure; !source.inputs.validate(4, validation_failure)) {
                observed_failure = validation_failure;
                return bool(false);
            }
            return bool(true);
        }()) {
            source.diagnostic = asset::DataDiagnostic{observed_failure.code, observed_failure.message};
        }
        return placement_sources.emplace(index, std::move(source)).first->second;
    }
    bool MaterialInstanceReader::prepare(const material_evidence::MaterialSnapshot &raw,
        const materials::Declaration &contract,
        std::uint32_t mesh_index,
        std::uint32_t requested,
        std::shared_ptr<const asset::MaterialInstancePreparations> &operation_output,
        diagnostics::Failure &operation_failure) {

        const auto d = fastfile::source_description();
        const auto &source = raw.source;
        const auto &id = source.identity;
        if (id.provider != d.identity.provider_id || id.family != d.identity.family_id ||
            id.format_version != d.identity.format_version || source.adapter_revision != d.adapter_revision) {
            operation_output = failed("unsupported_game",
                qcodex::localization::message("message.material-instance.instance_source_identity_unsupported"));
            return true;
        }

        if (!requested) {
            operation_output.reset();
            return true;
        }
        std::string read_10;
        if (!materials::declarations::optional(
                contract, "instance_producer", std::string{}, read_10, operation_failure)) {
            return false;
        }
        if (std::move(read_10) != "authored_pose_basis") {
            operation_output = failed("semantic_unknown",
                qcodex::localization::message(
                    "message.material-instance.selected_programme_declares_no_matching_instance_producer"));
            return true;
        }
        if (requested != 4) {
            operation_output = failed("config_invalid",
                qcodex::localization::message(
                    "message.material-instance.native_orientation_producer_output_shape_differs"));
            return true;
        }
        if (mesh_index >= this->meshes.size()) {
            operation_output = failed("invalid_content",
                qcodex::localization::message("message.material-instance.instance_mesh_is_outside_document"));
            return true;
        }
        if (!this->scene) {
            static const auto identity = [] {
                asset::MaterialInstancePreparation value;
                value.source = asset::MaterialInstanceSource::preview_identity;
                value.inputs =
                    material::InstanceMaterialInputs{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {1, 0, 0, 0}}};
                asset::MaterialInstancePreparations rows;
                rows.push_back(std::move(value));
                return std::make_shared<const asset::MaterialInstancePreparations>(std::move(rows));
            }();
            if (!identity->front().inputs->validate(requested, operation_failure)) {
                return false;
            }

            operation_output = identity;
            return true;
        }
        asset::MaterialInstancePreparations out;
        std::optional<std::pair<std::uint32_t, std::uint64_t>> shared_key;
        const auto &mesh_models = models_by_mesh[mesh_index];
        for (const auto model_index : mesh_models) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &model = this->scene->models[model_index];
            const auto &placements = placements_by_model[model_index];
            if (placements.empty()) {
                continue;
            }
            std::optional<std::uint32_t> owned_lod;
            std::size_t owners = 0;
            for (std::size_t level = 0; level < model.lods.size(); ++level) {
                if (std::ranges::find(model.lods[level].meshes, mesh_index) != model.lods[level].meshes.end()) {
                    ++owners;
                    owned_lod = static_cast<std::uint32_t>(level);
                }
            }
            const auto *mesh = owners == 1 ? &mesh_source(mesh_index) : nullptr;
            if (mesh_models.size() == 1 && mesh && !mesh->diagnostic && mesh->lod == *owned_lod) {
                shared_key = std::pair{model_index, mesh->model_key};
                if (const auto found = prepared_placements.find(*shared_key); found != prepared_placements.end()) {
                    QCODEX_MEASURE_COUNT(Ff25::MaterialInstancePreparationRowsReused, found->second->size());
                    operation_output = found->second;
                    return true;
                }
            }
            out.reserve(out.size() + placements.size());
            for (const auto index : placements) {
                if ((this->stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                asset::MaterialInstancePreparation result;
                result.source = asset::MaterialInstanceSource::scene_model;
                result.placement = index;
                if (!mesh) {
                    result.diagnostic = asset::DataDiagnostic{"invalid_content",
                        qcodex::localization::message(
                            "message.material-instance.selected_mesh_has_no_unique_placement_model_lod_owner")};
                } else {
                    if (mesh->diagnostic) {
                        result.diagnostic = mesh->diagnostic;
                    } else {
                        const auto &placement = placement_source(index);
                        if (placement.diagnostic) {
                            result.diagnostic = placement.diagnostic;
                        } else if (mesh->model_key != placement.model_key || mesh->lod != *owned_lod) {
                            result.diagnostic = asset::DataDiagnostic{"invalid_content",
                                qcodex::localization::message(
                                    "message.material-instance.placement_source_model_or_lod_differs")};
                        } else {
                            result.inputs = placement.inputs;
                        }
                    }
                }
                out.push_back(std::move(result));
            }
        }
        if (out.empty()) {
            operation_output = failed("semantic_unknown",
                qcodex::localization::message(
                    "message.material-instance.declared_native_orientation_has_no_matching_source_producer"));
            return true;
        }
        auto prepared = std::make_shared<const asset::MaterialInstancePreparations>(std::move(out));
        QCODEX_MEASURE_COUNT(Ff25::MaterialInstancePreparationRowsStored, prepared->size());
        if (shared_key) {
            prepared_placements.emplace(*shared_key, prepared);
        }
        operation_output = std::move(prepared);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
