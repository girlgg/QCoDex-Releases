#include <qcodex/localization/message.hpp>
#include "weapons.hpp"
#include "../catalog/occurrence.hpp"
#include "../name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <format>
#include <cctype>

namespace qcodex::asset_readers::ff25::weapons {
    namespace {

        bool extension(const std::filesystem::path &path, std::wstring expected) {
            auto actual = path.extension().wstring();
            for (auto &c : actual) {
                if (c >= L'A' && c <= L'Z') {
                    c += 32;
                }
            }
            return actual == expected;
        }
        bool origin_matches(const asset::AssetRef &ref,
            const std::optional<ModelOrigin> &origin,
            bool &output,
            diagnostics::Failure &failure) {
            if (!origin) {
                output = false;
                return true;
            }
            catalog_detail::Occurrence occurrence;
            if (!catalog_detail::occurrence(ref, occurrence, failure)) {
                return false;
            }
            if (ref.object_key != origin->region || occurrence.ordinal != origin->ordinal) {
                output = false;
                return true;
            }
            const auto &digest = origin->input_sha256;
            if (digest.size() != 64 ||
                !std::ranges::all_of(digest,
                    [](unsigned char c) {
                return std::isxdigit(c) != 0;
            }) ||
                ref.source_revision != digest) {
                output = false;
                return true;
            }
            std::error_code expected_error, observed_error;
            const auto expected = std::filesystem::canonical(ref.source_path, expected_error);
            std::filesystem::path path;
            if (!io::decode_path(origin->path, path, failure)) {
                return false;
            }
            const auto observed = std::filesystem::canonical(path, observed_error);
            output = !expected_error && !observed_error && expected == observed;
            return true;
        }
        bool resolve(const catalog::ReadSession &catalog,
            std::string_view source,
            std::uint64_t reference,
            std::span<const ModelCandidate> candidates,
            const std::optional<ModelOrigin> &origin,
            ModelResult &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::set<std::string> seen;
            std::vector<ModelResult> all, standalone, same, native;

            for (const auto &candidate : candidates) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &i = candidate.asset_id;
                if (!seen.insert(i).second) {
                    continue;
                }
                catalog::CatalogEntry detail;
                if (!candidate.reference && !catalog.asset(i, detail, operation_failure)) {
                    return false;
                }
                const auto &ref = candidate.reference ? *candidate.reference : detail.ref;
                const auto &name = candidate.reference ? candidate.name : detail.name;
                if (ref.type_id != "native:25:ddc67364" || !ref.native_key) {
                    continue;
                }
                const auto key = name_exchange::parse_hash(*ref.native_key, *name_exchange::rule_for_domain("asset"));
                if (!key || (*key & mask) != reference) {
                    continue;
                }
                // A display label is optional. The typed reference and the frozen
                // occurrence establish identity even when its name is still a hex key.
                ModelResult selected{name, i, {}};
                if ((name_exchange::asset_hash(name) & mask) == reference) {
                    selected.evidence = composition::RosterEvidence::verified_hash_match;
                }
                bool read_1;
                if (!origin_matches(ref, origin, read_1, operation_failure)) {
                    return false;
                }
                if (read_1) {
                    native.push_back(selected);
                }

                if (ref.source_id == source) {
                    same.push_back(selected);
                }
                if (extension(ref.source_path, L".xsub") && ref.object_key) {
                    standalone.push_back(selected);
                }
                all.push_back(std::move(selected));
            }

            if (native.size() == 1) {
                operation_output = native[0];
                return true;
            }
            if (origin) {
                operation_failure = {
                    "component_source_mismatch", "Weapon model candidates do not contain the proven native occurrence"};
                return false;
            }
            if (standalone.size() == 1) {
                operation_output = standalone[0];
                return true;
            }
            if (standalone.empty() && same.size() == 1) {
                operation_output = same[0];
                return true;
            }
            if (standalone.empty() && all.size() == 1) {
                operation_output = all[0];
                return true;
            }
            if (all.empty()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.weapon-components.no_model_candidate_with_matching_native_identity"));
                return false;
            }
            operation_failure = invalid(qcodex::localization::message(
                "message.weapon-components.the_model_has_multiple_sources_the_loaded_record_does_not_uniquely_determine_one"));
            return false;
        }
        /** @brief 普通配装先查附件本地外观，再在选定来源内区分世界和第一人称模型。 */
        bool attachment_model(const AttachmentData &attachment,
            const SlotReference &slot,
            const std::map<std::uint64_t, const WeaponRecord *> &records,
            bool viewmodel,
            const ModelReference *&output,
            std::string &appearance_source,
            diagnostics::Failure &failure) {
            if (slot.appearance_ordinal) {
                const auto match = records.find(*slot.appearance_ordinal);
                if (!attachment.use_blueprint_models || match == records.end() || match->second->kind != 158 ||
                    !match->second->appearance) {
                    failure = invalid(localization::message("message.weapon-components.unsupported_appearance"));
                    return false;
                }
                if (attachment.blueprint_error) {
                    failure = {attachment.blueprint_error->code, attachment.blueprint_error->message};
                    return false;
                }
                if (*attachment.use_blueprint_models) {
                    const auto &record = *match->second;
                    const auto key = raw(record.key);
                    if (!key || !(*key & mask) ||
                        std::ranges::find(attachment.blueprint_keys, *key & mask) == attachment.blueprint_keys.end()) {
                        failure = invalid(localization::message("message.weapon-components.foreign_appearance"));
                        return false;
                    }
                    output = viewmodel ? &record.appearance->view : &record.appearance->world;
                    appearance_source = std::format(" -> attachmentblueprint({})", record.ordinal);
                    return true;
                }
            }
            const auto branch = raw(attachment.branch_guard_fields.model_choice);
            if (!branch || (*branch & mask) != 0) {
                failure = invalid(localization::message(
                    "message.weapon-components.the_attachment_enables_an_unsupported_model_selection_branch"));
                return false;
            }
            for (const auto &model : attachment.model_references) {
                if (model.usage == (viewmodel ? "viewmodel" : "world")) {
                    output = &model;
                    return true;
                }
            }
            failure = viewmodel
                ? diagnostics::Failure{"first_person_models_unavailable", "附件没有已核验的第一人称模型字段"}
                : invalid(localization::message("message.weapon-components.the_attachment_lacks_a_world_model_field"));
            return false;
        }
    } // namespace
    bool base_model(
        const WeaponRecord &record, const ModelReference *&output, diagnostics::Failure &failure, bool viewmodel) {
        if (record.weapon && record.weapon->metadata) {
            for (const auto &model : record.weapon->metadata->model_references) {
                if (model.usage == (viewmodel ? "viewmodel" : "base")) {
                    output = &model;
                    return true;
                }
            }
        }
        failure = viewmodel
            ? diagnostics::Failure{"first_person_models_unavailable", "武器没有已核验的第一人称模型字段"}
            : invalid(localization::message("message.weapon-components.the_weapon_lacks_a_base_model_field"));
        return false;
    }
    bool supported_slots(
        const WeaponRecord &record, std::vector<SlotReference> &output, diagnostics::Failure &failure) {
        if (!record.blueprint || !zero(record.blueprint->model_0x38.raw) ||
            !zero(record.blueprint->extra_guard_fields.camo)) {
            failure = invalid(localization::message(
                "message.weapon-components.this_blueprint_contains_unsupported_base_model_camo_or_extra_attachment_configuration"));
            return false;
        }
        const auto &blueprint = *record.blueprint;
        for (const auto &extra : blueprint.extra_guard_fields.extra_attachments) {
            if (!zero(extra.raw) || extra.count != 0) {
                failure = invalid(localization::message(
                    "message.weapon-components.this_blueprint_contains_unsupported_base_model_camo_or_extra_attachment_configuration"));
                return false;
            }
        }
        std::array<const SlotReference *, 17> attachments{}, overrides{};
        for (const auto &slot : blueprint.slots) {
            if (!require_slot_reference(slot, failure)) {
                return false;
            }
            if (!slot.slot || *slot.slot >= attachments.size() || (slot.target_kind != 56 && slot.target_kind != 158)) {
                failure = invalid(localization::message("message.weapon-components.invalid_blueprint_slot"));
                return false;
            }
            auto &entry = (slot.target_kind == 56 ? attachments : overrides)[*slot.slot];
            if (entry) {
                failure = invalid(localization::message("message.weapon-components.duplicate_blueprint_slot"));
                return false;
            }
            entry = &slot;
        }
        std::vector<SlotReference> result;
        for (std::size_t i = 0; i < attachments.size(); ++i) {
            if (!attachments[i] || !overrides[i]) {
                failure = invalid(localization::message("message.weapon-components.missing_blueprint_slot"));
                return false;
            }
            auto &entry = result.emplace_back(*attachments[i]);
            const auto &appearance = *overrides[i];
            if (zero(appearance.raw)) {
                continue;
            }
            const auto &targets = appearance.target_occurrences;
            if (zero(entry.raw) || targets.empty() || !std::ranges::all_of(targets, [&](const auto &target) {
                return target.kind == 158 && target.object_id == targets.front().object_id;
            })) {
                failure = invalid(localization::message("message.weapon-components.unbound_appearance"));
                return false;
            }
            entry.appearance_ordinal = targets.front().ordinal;
        }
        output = std::move(result);
        return true;
    }
    bool components(const WeaponRecord &weapon,
        std::span<const SlotReference> slots,
        std::string_view configuration,
        bool is_default,
        const std::map<std::uint64_t, const WeaponRecord *> &records,
        const catalog::ReadSession &catalog,
        std::string_view source,
        std::map<std::uint64_t, ModelResult> &cache,
        ResolvedParts &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool viewmodel) {
        using namespace composition;
        ResolvedParts out;
        const ModelReference *read_1;
        if (!base_model(weapon, read_1, operation_failure, viewmodel)) {
            return false;
        }
        const auto &base = (*read_1);
        if (!require_slot_reference(base, operation_failure)) {
            return false;
        }

        const auto raw_base = raw(base.raw);
        if (!raw_base) {
            operation_failure =
                invalid(qcodex::localization::message("message.weapon-components.invalid_weapon_base_model_reference"));
            return false;
        }
        const auto reference = *raw_base & mask;
        if (!reference) {
            operation_failure = invalid(
                qcodex::localization::message("message.weapon-components.weapon_base_model_reference_is_empty"));
            return false;
        }
        // 一个配置中的每个候选共用同一基础模型。单独保存，避免与附件的键或来源混淆。
        const auto base_key = reference | ~mask;
        auto base_entry = cache.find(base_key);
        if (base_entry == cache.end()) {
            ModelResult value;
            if (!resolve(catalog,
                    source,
                    reference,
                    base.catalog_candidates,
                    base.resolved_origin,
                    value,
                    operation_failure,
                    stop)) {
                return false;
            }
            base_entry = cache.emplace(base_key, std::move(value)).first;
        }
        const auto &resolved = base_entry->second;
        out.ids.push_back(resolved.id);
        out.tags.push_back("0000000000000000");
        out.parts.push_back({WeaponPartSlot::weapon_right,
            std::format("{:016x}", reference),
            resolved.name,
            resolved.id,
            ComponentStatus::resolved,
            {},
            resolved.evidence,
            "weapon(" + std::to_string(weapon.ordinal) + ") base model " + base.offset});
        for (const auto &slot : slots) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (slot.target_kind != 56 || zero(slot.raw)) {
                continue;
            }
            if (!require_slot_reference(slot, operation_failure)) {
                return false;
            }

            std::map<std::string, const WeaponRecord *> bodies;
            for (const auto &target : slot.target_occurrences) {
                const auto found = records.find(target.ordinal);
                if (found != records.end() && found->second->kind == 56) {
                    bodies[found->second->object_id] = found->second;
                }
            }

            if (bodies.size() != 1) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.weapon-components.attachment_reference_does_not_uniquely_match_the_current_record"));
                return false;
            }
            const auto &attachment = *bodies.begin()->second;
            if (!attachment.attachment) {
                operation_failure = invalid(
                    localization::message("message.weapon-components.the_attachment_lacks_a_world_model_field"));
                return false;
            }
            const auto &guards = attachment.attachment->branch_guard_fields;
            if (is_default && !zero(guards.default_override)) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.weapon-components.default_configuration_contains_unsupported_conditional_attachment_substitutions"));
                return false;
            }
            const ModelReference *selected_model = nullptr;
            std::string appearance_source;
            if (!attachment_model(*attachment.attachment,
                    slot,
                    records,
                    viewmodel,
                    selected_model,
                    appearance_source,
                    operation_failure)) {
                return false;
            }
            const auto &model = *selected_model;
            if (!require_slot_reference(model, operation_failure)) {
                return false;
            }

            const auto raw_model = raw(model.raw);
            if (!raw_model) {
                operation_failure = invalid(
                    qcodex::localization::message("message.weapon-components.invalid_attachment_model_reference"));
                return false;
            }
            const auto key = *raw_model & mask;
            if (!key) {
                continue;
            }
            const auto tag = raw(guards.mount_tag);
            if (!tag) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.weapon-components.attachment_lacks_an_attachment_bone_field"));
                return false;
            }
            auto found = cache.find(key);
            if (found == cache.end()) {
                ModelResult result;
                if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                    ModelResult read_1;
                    if (!resolve(catalog,
                            source,
                            key,
                            model.catalog_candidates,
                            model.resolved_origin,
                            read_1,
                            read_attempt_1_failure,
                            stop)) {
                        return false;
                    }
                    result = std::move(read_1);
                    return true;
                }()) {
                    const auto &e = read_attempt_1_failure;
                    if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    result.error = e.message;
                }
                found = cache.emplace(key, std::move(result)).first;
            }
            if (!found->second.error.empty()) {
                operation_failure = invalid(found->second.error);
                return false;
            }
            const auto &value = found->second;
            out.ids.push_back(value.id);
            out.tags.push_back(std::format("{:016x}", *tag));
            out.parts.push_back({WeaponPartSlot::attachment,
                std::format("{:016x}", key),
                value.name,
                value.id,
                ComponentStatus::resolved,
                {},
                value.evidence,
                std::string(configuration) + " " + slot.offset.value_or("") + " -> attachment(" +
                    std::to_string(attachment.ordinal) + ")" + appearance_source + " " + model.offset});
        }

        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::weapons
