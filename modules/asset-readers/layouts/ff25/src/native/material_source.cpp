#include <qcodex/localization/message.hpp>
// Source record validation is distinct from image payload, geometry, per-instance and GPU readiness.
#include "material_source.hpp"
#include "material_images.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::native {
    bool material_source_record(const asset::ProviderPayload &payload,
        const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        std::optional<std::uint32_t> technique,
        material::SourceRecord &operation_output,
        MaterialError &operation_failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.material" || payload.version != 2) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-source.selected_material_source_has_an_unsupported_provider_format")};
            return false;
        }
        const auto &source = raw.source;
        const auto &identity = source.identity;
        material::SourceRecord result;
        result.identity = {{identity.provider, identity.family, identity.format_version}, source.adapter_revision};
        if (result.identity.format.provider_id != payload.provider_id || result.identity.format.family_id.empty() ||
            result.identity.format.format_version.empty() || result.identity.adapter_revision.empty()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-source.selected_material_source_has_no_complete_provider_identity")};
            return false;
        }
        result.format = payload.format;
        result.version = payload.version;
        MaterialError validated_failure;
        const bool validated = [&]() -> bool {
            if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                !packet.validate_record(operation_checked_failure)) {
                validated_failure = operation_checked_failure;
                return false;
            }
            if (!verify_material_draw_request(raw, technique, validated_failure)) {
                return false;
            }
            const material_evidence::Technique *selected;
            if (qcodex::asset_readers::ff25::native::MaterialError selected_input_failure;
                !material_technique(raw, technique, selected, selected_input_failure)) {
                validated_failure = selected_input_failure;
                return false;
            }

            if (!selected) {
                validated_failure = MaterialError(MaterialInputError{MaterialFailure::unresolved_source,
                    "native_main",
                    localization::message("message.material-source.selected_native_technique_snapshot_is_absent")});
                return false;
            }

            NativePassArguments validated_pass_arguments;
            if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                !material_pass_arguments(*selected, validated_pass_arguments, operation_checked_failure)) {
                validated_failure = operation_checked_failure;
                return false;
            }

            return true;
        }();
        if (validated) {
            result.status = material::SourceStatus::validated;
        } else {
            if (const auto *failure = std::get_if<diagnostics::Failure>(&validated_failure)) {
                operation_failure = MaterialError(*failure);
                return false;
            }
            const auto &issue = std::get<MaterialInputError>(validated_failure);
            result.status = material::SourceStatus::unavailable;
            result.reason = issue.operation + ": " + issue.detail;
        }

        operation_output = std::move(result);
        return true;
    }
    bool prepare_material_source(const asset::MaterialData &source,
        std::optional<std::uint32_t> technique,
        const material::InstanceDesc &authored,
        const material::ProgramInputSelection &selection,
        std::span<const asset::MaterialImage> images,
        const material::IProgramInputsResolver &programs,
        bool require_payloads,
        material::InstanceDesc &operation_output,
        MaterialError &operation_failure,
        const material_evidence::PreviewDrawRequest *request_context) {
        const auto &payload = source.payload;
        if (payload.provider_id != "native" || payload.format != "ff25.material" || payload.version != 2) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-source.selected_material_source_has_an_unsupported_provider_format")};
            return false;
        }
        material_evidence::MaterialSnapshot raw;
        if (diagnostics::Failure raw_failure; !material_evidence::read(payload, raw, raw_failure)) {
            operation_failure = raw_failure;
            return false;
        }
        if (request_context) {
            if (raw.preview_request && *raw.preview_request != *request_context) {
                operation_failure = MaterialInputError{MaterialFailure::unresolved_source,
                    "native_draw_request",
                    "Retained and actual preview request contexts differ"};
                return false;
            }
            raw.preview_request = *request_context;
        }
        if (!verify_material_draw_request(raw, technique, operation_failure)) {
            return false;
        }
        const auto packet = MaterialPacket::program_inputs(raw, images.size());
        if (raw.logical_key != source.logical_key) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.material-source.selected_material_source_key_differs_from_its_document_entry")};
            return false;
        }

        std::vector<std::uint32_t> formats;
        for (const auto &image : images) {
            formats.push_back(image.description.dxgi_format);
        }
        material::InstanceDesc prepared_input_value;
        if (!cod_material_system().prepare_instance(raw,
                packet,
                technique,
                formats,
                authored,
                selection,
                programs,
                prepared_input_value,
                operation_failure)) {
            return false;
        }
        auto prepared = std::move(prepared_input_value);
        bool validate_unconsumed_base_gate = true;
        if (prepared.matched) {
            const auto definitions = cod_program_definitions();
            const auto definition =
                std::ranges::find(definitions, prepared.matched->rule_id, &CodProgramDefinition::id);
            if (definition != definitions.end()) {
                validate_unconsumed_base_gate = definition->validate_unconsumed_base_gate;
                if (!definition->required_native_frame_inputs.empty()) {
                    std::string detail = definition->id + ": native frame inputs are unavailable from this file source:";
                    for (const auto &input : definition->required_native_frame_inputs) {
                        detail += "\n" + input;
                    }
                    operation_failure = diagnostics::Failure{"native_frame_inputs_unavailable", std::move(detail)};
                    return false;
                }
            }
        }
        material::SourceRecord read_2;
        if (!material_source_record(payload, raw, packet, technique, read_2, operation_failure)) {
            return false;
        }
        prepared.source_record = std::move(read_2);
        MaterialDemand demand(raw, packet, validate_unconsumed_base_gate);
        if (!demand.initialize(selection.inputs, operation_failure)) {
            return false;
        }
        NativeMaterialBindings bindings{prepared.textures, prepared.params};
        if (!publish_material_images(raw, packet, demand, technique, images, bindings, operation_failure)) {
            return false;
        }
        if (require_payloads) {
            if (!validate_material_image_payloads(demand.contract(), bindings, images, operation_failure)) {
                return false;
            }
        }
        prepared.textures = std::move(bindings.textures);
        prepared.params = std::move(bindings.params);

        qcodex::material::ProgramInputSelection prepared_program_inputs;
        if (diagnostics::Failure prepared_program_inputs_failure; !programs.select_provider_inputs(
                prepared, prepared_program_inputs, prepared_program_inputs_failure, "ff25.material")) {
            operation_failure = prepared_program_inputs_failure;
            return false;
        }
        if (std::move(prepared_program_inputs) != selection) {
            operation_failure = diagnostics::Failure{"material_config_invalid",
                qcodex::localization::message(
                    "message.material-source.prepared_source_inputs_changed_the_selected_material_program")};
            return false;
        }

        operation_output = std::move(prepared);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
