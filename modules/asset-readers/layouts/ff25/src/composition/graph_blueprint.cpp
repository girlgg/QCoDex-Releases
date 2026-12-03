#include <qcodex/localization/message.hpp>
// Blueprints are caller-selected provider inputs and require independent source validation.
#include "graph.hpp"
#include "blueprint_records.hpp"
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <charconv>
#include <format>
#include <set>

namespace qcodex::asset_readers::ff25::graph {
    namespace {
        constexpr std::string_view schema = "ff25.attachment-blueprint-compositions/1";
        diagnostics::Failure fail(const char *code, localization::Text message) {
            return {code, std::move(message)};
        }
        bool parse(std::span<const std::byte> bytes, blueprint::Document &output, diagnostics::Failure &failure) {
            const std::string_view text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            blueprint::Document candidate;
            const auto error = glz::read<serialization::JsonReadOptions{}>(candidate, text);
            if (error) {
                if (error.ec == glz::error_code::constraint_violated && !error.custom_error_message.empty()) {
                    failure = fail("blueprint_input_unreadable",
                        localization::message(
                            "message.graph-blueprint.blueprint_composition_input_contains_duplicate_fields_or_attachments_owner_keys",
                            {std::string(error.custom_error_message)}));
                } else {
                    failure = fail("blueprint_input_unreadable",
                        localization::message(
                            "message.graph-blueprint.invalid_json_field_types_or_required_fields_in_blueprint_composition_input"));
                }
                return false;
            }
            output = std::move(candidate);
            return true;
        }
        bool integrity(const blueprint::Document &file, diagnostics::Failure &failure) {
            const auto &attachment_blueprints = file.attachment_blueprints.value;
            const auto &weapon_blueprints = file.weapon_blueprints.value;
            const auto &meta = *file.meta.value;
            if (meta.n_attachment_blueprints.value != attachment_blueprints.size() ||
                meta.n_weapon_blueprints.value != weapon_blueprints.size()) {
                failure = fail("blueprint_input_corrupt",
                    localization::message(
                        "message.graph-blueprint.blueprint_meta_counts_do_not_match_actual_body_counts"));
                return false;
            }
            std::set<std::uint64_t> owners;
            for (const auto &row : attachment_blueprints) {
                const auto &identity = row.identity.value;
                if (identity.type_enum.value != 158 || !owners.insert(identity.owner_index.value).second) {
                    failure = fail("blueprint_input_corrupt",
                        localization::message(
                            "message.graph-blueprint.attachment_blueprints_has_incorrect_types_or_duplicate_owner_index"));
                    return false;
                }
            }
            owners.clear();
            for (const auto &row : weapon_blueprints) {
                const auto &identity = row.identity.value;
                const auto owner = identity.owner_index.value;
                if (identity.type_enum.value != 157 || !owners.insert(owner).second) {
                    failure = fail("blueprint_input_corrupt",
                        localization::message(
                            "message.graph-blueprint.weapon_blueprints_has_incorrect_types_or_duplicate_owner_index"));
                    return false;
                }
                std::set<std::uint64_t> offsets;
                for (const auto &edge : row.slot_edges.value) {
                    const auto offset = edge.slot_offset.value;
                    if (edge.bp_owner.value != owner || offset < 0x48 || offset > 0xc0 || offset % 8 ||
                        !offsets.insert(offset).second) {
                        failure = fail("blueprint_input_corrupt",
                            localization::message(
                                "message.graph-blueprint.invalid_weaponblueprint_slot_owner_offset_or_duplicate_offset"));
                        return false;
                    }
                }
            }
            return true;
        }
        class InputLease final : public asset::ISourceLease {
        public:
            explicit InputLease(std::shared_ptr<const io::ReadOnlyFile> file) : file(std::move(file)) {}
            bool verify(diagnostics::Failure &operation_failure) const override {
                return this->file->verify(operation_failure);
            }

        private:
            std::shared_ptr<const io::ReadOnlyFile> file;
        };
        bool owner_number(std::string text, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
            std::string read_1;
            if (!trim(text, read_1, operation_failure)) {
                return false;
            }
            text = std::move(read_1);
            if (text.starts_with('+')) {
                text.erase(0, 1);
            }
            std::uint64_t result = 0;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
            if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
                operation_failure = fail("blueprint_selection_invalid",
                    qcodex::localization::message(
                        "message.graph-blueprint.blueprint_selection_must_be_157_ordinal_or_158_ordinal"));
                return false;
            }
            operation_output = result;
            return true;
        }
    } // namespace
    BlockedState blueprint_blocked() {
        return {
            qcodex::localization::message(
                "message.graph-blueprint.no_blueprint_import_request_provided_157_158_blueprints_must_come_from_versioned_composition"),
            qcodex::localization::message(
                "message.graph-blueprint.provide_blueprint_input_and_blueprint_157_ordinal_or_158_ordinal_to_import_a")};
    }
    BlockedState camo_blocked() {
        return {qcodex::localization::message(
                    "message.graph-blueprint.camo_binding_evidence_is_absent_for_the_current_build_no_body_level_camo"),
            qcodex::localization::message(
                "message.graph-blueprint.camo_binding_requires_evidence_outside_the_body_layer_ff_cdn_descriptors_or_runtime")};
    }
    BlockedState dual_wield_blocked() {
        return {
            qcodex::localization::message(
                "message.graph-blueprint.no_local_akimbo_configuration_asset_no_body_level_dual_wield_discriminator"),
            qcodex::localization::message(
                "message.graph-blueprint.requires_weapon_57_field_semantics_or_runtime_capture")};
    }
    bool import_blueprint(
        const BlueprintRequest &request, BlueprintImport &output, diagnostics::Failure &failure, std::stop_token stop) {
        std::string selection;
        if (!trim(request.selection, selection, failure)) {
            return false;
        }
        const auto separator = selection.find(':');
        if (separator == std::string::npos) {
            failure = fail("blueprint_selection_invalid",
                localization::message(
                    "message.graph-blueprint.blueprint_selection_must_be_157_ordinal_or_158_ordinal"));
            return false;
        }
        std::string type;
        if (!trim(std::string_view(selection).substr(0, separator), type, failure)) {
            return false;
        }
        if (type != "157" && type != "158") {
            failure = fail("blueprint_selection_invalid",
                localization::message(
                    "message.graph-blueprint.blueprint_selection_must_be_157_ordinal_or_158_ordinal"));
            return false;
        }
        BlueprintImport result;
        result.type = type == "157" ? 157 : 158;
        if (!owner_number(selection.substr(separator + 1), result.owner, failure)) {
            return false;
        }
        io::ReadOnlyFile opened;
        if (!io::ReadOnlyFile::open(request.input, opened, failure)) {
            return false;
        }
        auto input = std::make_shared<const io::ReadOnlyFile>(std::move(opened));
        std::vector<std::byte> bytes;
        if (!input->read_bytes(0, static_cast<std::size_t>(input->opened_observation().size), bytes, failure, stop)) {
            return false;
        }
        std::string digest;
        if (!crypto::sha256(bytes, digest, failure, stop)) {
            return false;
        }
        blueprint::Document file;
        if (!parse(bytes, file, failure) || !input->verify(failure)) {
            return false;
        }
        if (file.schema.value != schema) {
            failure = fail("blueprint_schema_unsupported",
                localization::message("message.graph-blueprint.unsupported_blueprint_composition_input_schema"));
            return false;
        }
        if (!file.provenance.value || !file.meta.value) {
            failure = fail("blueprint_provenance_missing",
                localization::message(
                    "message.graph-blueprint.blueprint_composition_input_lacks_provenance_or_the_meta_count_block"));
            return false;
        }
        const auto &provenance = *file.provenance.value;
        bool incomplete = provenance.capture_runs.value.empty();
        for (const auto *value : {&provenance.task.value,
                 &provenance.dedup_key.value,
                 &provenance.capture_run5_sha256.value,
                 &provenance.capture_run6_sha256.value,
                 &provenance.mode.value}) {
            std::string trimmed;
            if (!trim(*value, trimmed, failure)) {
                return false;
            }
            incomplete = incomplete || trimmed.empty();
        }
        if (incomplete) {
            failure = fail("blueprint_provenance_incomplete",
                localization::message(
                    "message.graph-blueprint.blueprint_composition_input_has_missing_or_empty_provenance_fields_a_file_digest_cannot"));
            return false;
        }
        if (!integrity(file, failure)) {
            return false;
        }
        const blueprint::Identity *identity = nullptr;
        const blueprint::AttachmentBlueprint *attachment = nullptr;
        const blueprint::WeaponBlueprint *weapon = nullptr;
        if (result.type == 158) {
            for (const auto &row : file.attachment_blueprints.value) {
                if (row.identity.value.owner_index.value == result.owner) {
                    attachment = &row;
                    identity = &row.identity.value;
                    break;
                }
            }
        } else {
            for (const auto &row : file.weapon_blueprints.value) {
                if (row.identity.value.owner_index.value == result.owner) {
                    weapon = &row;
                    identity = &row.identity.value;
                    break;
                }
            }
        }
        if (!identity) {
            failure = fail("blueprint_selection_not_found",
                localization::message("message.graph-blueprint.selected_blueprint_is_absent_from_the_input_file"));
            return false;
        }
        auto &proof = result.provenance;
        proof.input_sha256 = digest;
        proof.schema = file.schema.value;
        proof.source_task = provenance.task.value;
        proof.capture_runs = provenance.capture_runs.value;
        proof.capture_mode = provenance.mode.value;
        proof.dedup_key = provenance.dedup_key.value;
        proof.capture_input_shas = {provenance.capture_run5_sha256.value, provenance.capture_run6_sha256.value};
        proof.catalog = provenance.catalog.value;
        proof.selection_type_enum = identity->type_enum.value;
        proof.selection_owner_index = identity->owner_index.value;
        proof.selection_name_hash = identity->name_hash.value;
        proof.selection_struct_size = identity->struct_size.value;
        proof.selection_stream_offset = identity->stream_offset.value;
        if (attachment) {
            const auto &table = attachment->property_table.value;
            result.entry_count = table.count.value;
            std::set<std::uint32_t> indexes;
            for (const auto &entry : table.entries.value) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index = entry.index.value;
                if (!indexes.insert(index).second) {
                    failure = fail("blueprint_input_corrupt",
                        localization::message(
                            "message.graph-blueprint.attachmentblueprint_property_table_contains_duplicate_indices"));
                    return false;
                }
                if (entry.kind.value != 5) {
                    ++result.non_string_entries;
                    continue;
                }
                std::string name;
                if (entry.name.value && !trim(*entry.name.value, name, failure)) {
                    return false;
                }
                if (name.empty()) {
                    ++result.slot_unset;
                } else {
                    ++result.imported;
                    result.nodes.push_back(
                        {name, std::format("attachmentblueprint({}).property_table[{}]", result.owner, index), {}});
                }
            }
        } else if (weapon) {
            result.entry_count = static_cast<std::uint32_t>(weapon->slot_edges.value.size());
            for (const auto &edge : weapon->slot_edges.value) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto owner = edge.att_owner.value;
                const auto found = file.attachments.value.find(std::to_string(owner));
                std::string name;
                if (found != file.attachments.value.end()) {
                    ++result.imported;
                    name = found->second.value.name.value;
                } else {
                    name = "attachment:" + std::to_string(owner);
                }
                result.nodes.push_back({std::move(name),
                    std::format("weaponblueprint({})+0x{:x}", edge.bp_owner.value, edge.slot_offset.value),
                    owner});
            }
        }
        result.lease = std::make_shared<const InputLease>(std::move(input));
        if (!result.lease->verify(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::graph
