#include <qcodex/localization/message.hpp>
#include "weapons.hpp"
#include <format>

namespace qcodex::asset_readers::ff25::weapons {
    namespace {
        using namespace composition;
        asset::DataDiagnostic diagnostic(localization::Text message) {
            return {"weapon_preview_unresolved", std::move(message)};
        }
        bool appearance(std::string selection,
            std::optional<localization::Text> label,
            std::string identity,
            std::string_view input,
            std::string_view name,
            const std::function<bool(ResolvedParts &, diagnostics::Failure &)> &load,
            std::vector<asset::DataDiagnostic> &diagnostics,
            WeaponAppearance &operation_output,
            diagnostics::Failure &operation_failure) {
            WeaponAppearance out;
            out.selection = std::move(selection);
            out.name = std::move(label);
            if (diagnostics::Failure read_attempt_4_failure; ![&]() -> bool {
                ResolvedParts parts;
                if (!load(parts, read_attempt_4_failure)) {
                    return false;
                }
                if (!parts.ids.empty()) {
                    WeaponSelection preview;
                    preview.blueprint_identity = identity;
                    preview.roster_input_sha256 = input;
                    preview.display_name = name;
                    preview.model_asset_ids = std::move(parts.ids);
                    preview.mount_tags = std::move(parts.tags);
                    out.preview = std::move(preview);
                }
                out.parts = std::move(parts.parts);
                return true;
            }()) {
                const auto &e = read_attempt_4_failure;
                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                diagnostics.push_back(diagnostic(e.message));
                out.parts.push_back({WeaponPartSlot::attachment,
                    std::move(identity),
                    {},
                    {},
                    ComponentStatus::unsupported,
                    diagnostic(e.message),
                    RosterEvidence::proven_body,
                    out.selection});
            }
            operation_output = std::move(out);
            return true;
        }
        bool blueprints(
            const WeaponRecord &weapon, const std::vector<SlotReference> *&output, diagnostics::Failure &failure) {
            if (!weapon.weapon) {
                failure = invalid(
                    localization::message("message.weapon-roster.weapon_blueprint_array_count_is_missing_or_invalid"));
                return false;
            }
            const auto &value = weapon.weapon->blueprints;
            if (value.error) {
                failure = invalid(localization::message("message.weapon-roster.could_not_read_weapon_blueprint_array"));
                return false;
            }
            const auto &rows = value.entries;
            if (rows.size() != value.count || (!rows.empty() && (!raw(value.reference) || zero(value.reference)))) {
                failure = invalid(
                    localization::message("message.weapon-roster.weapon_blueprint_array_was_not_read_completely"));
                return false;
            }
            for (std::size_t i = 0; i < rows.size(); ++i) {
                if (rows[i].index != i || !raw(rows[i].raw)) {
                    failure = invalid(
                        localization::message("message.weapon-roster.weapon_blueprint_array_was_not_read_completely"));
                    return false;
                }
            }
            output = &rows;
            return true;
        }
    } // namespace
    bool roster(const Snapshot &snapshot,
        const catalog::ReadSession &catalog,
        const roster_names::Tables &labels,
        std::map<std::string, std::optional<std::uint64_t>> &label_keys,
        composition::Weapons &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const composition::RosterProgressSink &progress) {
        using namespace composition;
        Weapons out;
        const auto &records = snapshot.data.records;
        std::map<std::uint64_t, const WeaponRecord *> by_ordinal;
        for (const auto &record : records) {
            by_ordinal[record.ordinal] = &record;
        }
        const auto &input = snapshot.data.input_sha256;
        const auto &source = snapshot.data.source_id;
        const auto &source_name = snapshot.data.source;
        out.input_sha256 = input;
        std::map<std::uint64_t, ModelResult> resolved;
        std::size_t count = 0, done = 0;
        for (const auto &record : records) {
            count += record.kind == 57;
        }
        for (const auto &weapon : records) {
            if (weapon.kind == 57) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (progress) {
                    progress({"weapon.resolve_weapon",
                        qcodex::localization::message(
                            "message.weapon-roster.match_weapons_and_blueprints", {source_name}),
                        done++,
                        count});
                }
                const std::vector<SlotReference> *entries = nullptr;
                if (diagnostics::Failure read_attempt_3_failure; ![&]() -> bool {
                    const std::vector<SlotReference> *read_1;
                    if (!blueprints(weapon, read_1, read_attempt_3_failure)) {
                        return false;
                    }
                    entries = read_1;
                    return true;
                }()) {
                    const auto &e = read_attempt_3_failure;
                    if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    out.blocked.push_back({"weapon_blueprints",
                        source + " weapon(" + std::to_string(weapon.ordinal) + "): " + e.message,
                        qcodex::localization::message(
                            "message.weapon-roster.confirm_blueprint_configuration_sources_are_complete_and_readable_then_refresh")});
                }
                Weapon row;
                if (!weapon.weapon) {
                    operation_failure = invalid(localization::message("message.weapon-editor.weapon_record_missing"));
                    return false;
                }
                row.family = weapon.weapon->verified_name.value_or(weapon.key);
                const auto label = raw(weapon.weapon->name_key);
                std::optional<std::uint64_t> label_key;
                if (label && *label && labels.entries.contains(*label) &&
                    roster_names::preferred(labels.entries.at(*label))) {
                    label_key = *label;
                }
                const auto old = label_keys.find(row.family);
                if (old == label_keys.end()) {
                    label_keys.emplace(row.family, label_key);
                } else if (old->second != label_key) {
                    old->second.reset();
                }
                row.names = labels.lookup(label.value_or(0), row.family);
                row.display_name = roster_names::preferred(row.names);
                const auto display = row.display_name.value_or(row.family);
                bool has_base = false;
                if (diagnostics::Failure read_attempt_2_failure; ![&]() -> bool {
                    const ModelReference *read_1;
                    if (!base_model(weapon, read_1, read_attempt_2_failure)) {
                        return false;
                    }
                    const auto key = raw(read_1->raw);
                    has_base = key && (*key & mask) != 0;
                    return true;
                }()) {
                    const auto &issue = read_attempt_2_failure;
                    if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                        operation_failure = diagnostics::Failure(issue);
                        return false;
                    }
                }
                bool has_fixed = false;
                for (const auto &slot : weapon.weapon->default_attachments) {
                    has_fixed |= !zero(slot.raw);
                }
                if (has_base || has_fixed) {
                    const auto selection = source + ":57:" + std::to_string(weapon.ordinal) + ":default";
                    const auto identity = input + ":" + selection + ":" + weapon.key;
                    WeaponAppearance read_3;
                    if (!appearance(selection,
                            qcodex::localization::message("message.weapons-controller.default_appearance"),
                            identity,
                            input,
                            display,
                            [&](ResolvedParts &operation_output, diagnostics::Failure &operation_failure) -> bool {
                        std::vector<SlotReference> read_1;
                        if (!defaults(weapon, read_1, operation_failure)) {
                            return false;
                        }
                        qcodex::asset_readers::ff25::weapons::ResolvedParts read_2;
                        if (!components(weapon,
                                read_1,
                                selection,
                                true,
                                by_ordinal,
                                catalog,
                                source,
                                resolved,
                                read_2,
                                operation_failure,
                                stop)) {
                            return false;
                        }
                        operation_output = std::move(read_2);
                        return true;
                    },
                            row.diagnostics,
                            read_3,
                            operation_failure)) {
                        return false;
                    }
                    row.default_appearance = std::move(read_3);
                }
                std::set<std::uint64_t> seen;
                if (entries) {
                    for (const auto &entry : *entries) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        if (zero(entry.raw)) {
                            continue;
                        }
                        if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                            return require_slot_reference(entry, read_attempt_1_failure);
                        }()) {
                            const auto &e = read_attempt_1_failure;
                            if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                operation_failure = diagnostics::Failure(e);
                                return false;
                            }
                            row.diagnostics.push_back({e.code, e.message});
                            continue;
                        }
                        const auto &targets = entry.target_occurrences;
                        if (targets.empty()) {
                            row.diagnostics.push_back(diagnostic(localization::message(
                                "message.weapon-roster.weapon_blueprint_reference_has_no_corresponding_record")));
                            continue;
                        }
                        std::map<std::string, const WeaponRecord *> bodies;
                        for (const auto &target : targets) {
                            const auto found = by_ordinal.find(target.ordinal);
                            if (found != by_ordinal.end() && found->second->kind == 157) {
                                bodies.try_emplace(found->second->object_id, found->second);
                            }
                        }
                        if (bodies.size() != 1) {
                            row.diagnostics.push_back(diagnostic(qcodex::localization::message(
                                "message.weapon-roster.weapon_blueprint_reference_does_not_uniquely_match_the_currently_loaded_record")));
                            continue;
                        }
                        const auto &bp = *bodies.begin()->second;
                        const auto ordinal = bp.ordinal;
                        if (!seen.insert(ordinal).second) {
                            continue;
                        }
                        const auto selection = source + ":157:" + std::to_string(ordinal);
                        const auto identity = input + ":" + selection + ":" + bp.key;
                        WeaponAppearance read_5;
                        if (!appearance(selection,
                                {},
                                identity,
                                input,
                                display,
                                [&](ResolvedParts &operation_output, diagnostics::Failure &operation_failure) -> bool {
                            std::span<const SlotReference> read_1;
                            if (!supported_slots(bp, read_1, operation_failure)) {
                                return false;
                            }
                            qcodex::asset_readers::ff25::weapons::ResolvedParts read_2;
                            if (!components(weapon,
                                    read_1,
                                    "weaponblueprint(" + std::to_string(ordinal) + ")",
                                    false,
                                    by_ordinal,
                                    catalog,
                                    source,
                                    resolved,
                                    read_2,
                                    operation_failure,
                                    stop)) {
                                return false;
                            }
                            operation_output = std::move(read_2);
                            return true;
                        },
                                row.diagnostics,
                                read_5,
                                operation_failure)) {
                            return false;
                        }
                        row.blueprints.push_back(std::move(read_5));
                    }
                }
                const auto bind_source = [&](WeaponAppearance &value, diagnostics::Failure &failure) {
                    if (!value.preview) {
                        return true;
                    }
                    std::string data;
                    if (!encode_record(
                            AssemblySource{input, value.selection, source_name, weapon.key}, data, failure)) {
                        return false;
                    }
                    value.preview->assembly_source = {"native",
                        "ff25.weapon-assembly-source",
                        1,
                        std::vector<std::uint8_t>(data.begin(), data.end())};
                    return true;
                };
                if (row.default_appearance && !bind_source(*row.default_appearance, operation_failure)) {
                    return false;
                }
                for (auto &value : row.blueprints) {
                    if (!bind_source(value, operation_failure)) {
                        return false;
                    }
                }
                if (row.default_appearance || !row.blueprints.empty()) {
                    out.weapons.push_back(std::move(row));
                }
            }
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::weapons
