#include <qcodex/localization/message.hpp>
// Edit native source-bound world slots.
#include "weapons.hpp"
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff25::weapons {
    namespace {
        diagnostics::Failure bad(const char *code, localization::Text text) {
            return diagnostics::Failure{code, text};
        }
        bool decimal(std::string_view text, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
            std::uint64_t value = 0;
            if (text.starts_with('+')) {
                text.remove_prefix(1);
            }
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || text.empty()) {
                operation_failure = bad(
                    "invalid_input", qcodex::localization::message("message.weapon-editor.invalid_attachment_index"));
                return false;
            }
            operation_output = value;
            return true;
        }
        SlotReference entry_for(const SlotReference &entry, std::size_t slot) {
            auto result = entry;
            result.slot = slot;
            result.target_kind = 56;
            result.offset = localization::render(localization::message("message.weapon-editor.slot", {slot}), "en");
            return result;
        }
        bool same_object(const SlotReference &a, const SlotReference &b) {
            for (const auto &left : a.target_occurrences) {
                for (const auto &right : b.target_occurrences) {
                    if (left.object_id == right.object_id) {
                        return true;
                    }
                }
            }
            return false;
        }
    } // namespace
    bool edit(const Snapshot &snapshot,
        const catalog::ReadSession &catalog,
        const asset::ProviderPayload &payload,
        const std::optional<std::vector<composition::WeaponSlotSelection>> &selections,
        bool prepare_parts,
        Edited &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool verify_inputs,
        bool viewmodel,
        std::optional<bool> dual_wield,
        OptionCache *browser) {
        if (payload.provider_id != "native" || payload.format != "ff25.weapon-assembly-source" ||
            payload.version != 1) {
            operation_failure = bad("invalid_input",
                qcodex::localization::message("message.weapon-editor.invalid_weapon_slot_source_version"));
            return false;
        }
        AssemblySource source;
        if (!read_assembly_source(payload.bytes, source, operation_failure)) {
            return false;
        }
        if (snapshot.data.input_sha256 != source.input) {
            operation_failure = bad("weapon_source_changed",
                qcodex::localization::message(
                    "message.weapon-editor.weapon_source_updated_refresh_relationships_and_retry"));
            return false;
        }
        const auto &records = snapshot.data.records;
        OptionCache local;
        auto &lookup = browser ? *browser : local;
        auto &bodies = lookup.bodies;
        auto &by_ordinal = lookup.records;
        if (lookup.key != source.weapon_key || by_ordinal.empty()) {
            lookup = {};
            lookup.key = source.weapon_key;
            for (const auto &record : records) {
                by_ordinal.emplace(record.ordinal, &record);
                if (record.kind == 57 && record.key == source.weapon_key) {
                    bodies.emplace(record.object_id, &record);
                }
            }
        }
        if (bodies.size() != 1) {
            operation_failure = bad("semantic_unknown",
                qcodex::localization::message("message.weapon-editor.weapon_source_not_uniquely_resolved"));
            return false;
        }
        const auto &weapon = *bodies.begin()->second;
        const auto &identity = source.selection;
        std::vector<SlotReference> initial;
        if (identity.ends_with(":default")) {
            std::vector<SlotReference> read_4;
            if (!defaults(weapon, read_4, operation_failure)) {
                return false;
            }
            initial = std::move(read_4);
        } else {
            const auto at = identity.rfind(':');
            if (at == std::string::npos) {
                operation_failure = bad("invalid_input",
                    qcodex::localization::message("message.weapon-editor.invalid_blueprint_selection"));
                return false;
            }
            std::uint64_t ordinal;
            if (!decimal(std::string_view(identity).substr(at + 1), ordinal, operation_failure)) {
                return false;
            }
            const auto found = by_ordinal.find(ordinal);
            if (found == by_ordinal.end() || found->second->kind != 157) {
                operation_failure = bad(
                    "input_missing", qcodex::localization::message("message.weapon-editor.blueprint_record_missing"));
                return false;
            }
            if (!supported_slots(*found->second, initial, operation_failure)) {
                return false;
            }
        }
        if (!weapon.weapon || weapon.weapon->attachment_arrays.size() != 17) {
            operation_failure =
                bad("input_missing", localization::message("message.weapon-editor.attachment_slot_array_incomplete"));
            return false;
        }
        const auto &arrays = weapon.weapon->attachment_arrays;
        std::set<std::string> seen;
        if (selections) {
            for (const auto &item : *selections) {
                if (!seen.insert(item.slot).second) {
                    operation_failure = bad("invalid_input",
                        qcodex::localization::message("message.weapon-editor.duplicate_attachment_slot"));
                    return false;
                }
            }
        }
        Edited out;
        out.options.identity = snapshot.source.identity;
        out.options.source = payload;
        out.options.lease = snapshot.source.lease;
        std::optional<std::pair<std::size_t, std::size_t>> dual_option;
        bool ambiguous_dual_option = false;
        if (viewmodel) {
            for (const auto &row : arrays) {
                if (row.error || row.slot >= max_index.size() || row.count != row.entries.size()) {
                    continue;
                }
                const auto length = std::min<std::size_t>(row.entries.size(), max_index[row.slot]);
                for (std::size_t n = 0; n < length; ++n) {
                    const auto &entry = row.entries[n];
                    const WeaponRecord *record = nullptr;
                    bool ambiguous = false;
                    for (const auto &target : entry.target_occurrences) {
                        const auto found = by_ordinal.find(target.ordinal);
                        if (found == by_ordinal.end() || found->second->kind != 56) {
                            continue;
                        }
                        ambiguous |= record && record->object_id != found->second->object_id;
                        record = found->second;
                    }
                    if (!ambiguous && record && record->attachment && entry.index == n &&
                        record->attachment->branch_guard_fields.dual_wield.value_or(false)) {
                        ambiguous_dual_option |= dual_option.has_value();
                        dual_option = {row.slot, n + 1};
                    }
                }
            }
        }
        if (ambiguous_dual_option) {
            dual_option.reset();
        }
        if (dual_wield && !dual_option) {
            operation_failure = bad("dual_wield_unavailable", "当前武器的原生双持附件未能唯一确认");
            return false;
        }
        std::vector<SlotReference> chosen;
        std::map<std::uint64_t, ModelResult> cache;
        const auto &source_id = snapshot.data.source_id;
        for (std::size_t slot = 0; slot < 17; ++slot) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto id = std::to_string(slot);
            const auto found = std::ranges::find_if(arrays, [&](const auto &row) {
                return row.slot == slot;
            });
            if (found == arrays.end()) {
                operation_failure = bad(
                    "input_missing", qcodex::localization::message("message.weapon-editor.attachment_slot_missing"));
                return false;
            }
            const auto &row = *found;
            const auto &entries = row.entries;
            bool complete = !row.error && row.count == entries.size();
            for (std::size_t n = 0; n < entries.size(); ++n) {
                complete &= entries[n].index == n;
            }
            const std::uint64_t count = row.count & 0xffff;
            const auto length = std::min<std::size_t>(entries.size(), count);
            const SlotReference *selected = nullptr;
            for (const auto &item : initial) {
                if (item.slot == slot) {
                    selected = &item;
                    break;
                }
            }
            std::size_t selected_index = 0;
            if (selected) {
                for (std::size_t n = 0; n < length; ++n) {
                    if (same_object(*selected, entries[n])) {
                        selected_index = n + 1;
                        break;
                    }
                }
            }
            composition::WeaponSlot result;
            result.id = id;
            result.label = qcodex::localization::message("message.weapon-editor.slot", {slot + 1});
            result.selected = std::to_string(selected_index);
            if (!complete) {
                result.unavailable = qcodex::localization::message(
                    "message.weapon-editor.candidate_inputs_for_this_slot_are_incomplete");
            } else if (selected && !zero(selected->raw) && !selected_index) {
                result.unavailable = qcodex::localization::message(
                    "message.weapon-editor.the_configured_attachment_is_not_a_resolved_candidate_for_this_slot");
            }
            if (selections) {
                for (const auto &item : *selections) {
                    if (item.slot == id) {
                        result.selected = item.option;
                        break;
                    }
                }
            }
            std::uint64_t index;
            if (!decimal(result.selected, index, operation_failure)) {
                return false;
            }
            if (dual_option && dual_option->first == slot) {
                if (dual_wield) {
                    if (*dual_wield) {
                        index = dual_option->second;
                    } else if (index == dual_option->second) {
                        index = 0;
                    }
                }
                out.dual_wield = index == dual_option->second;
                for (std::size_t hand = 0; hand < out.hand_animations.size(); ++hand) {
                    const auto &key = weapon.weapon->hand_animation_keys[hand];
                    if (!key.empty()) {
                        out.hand_animations[hand] = {"native:25:acf77102", key};
                    }
                }
            }
            if (index > max_index[slot] || index > length || (selections && result.unavailable)) {
                operation_failure = bad("invalid_input",
                    qcodex::localization::message(
                        "message.weapon-editor.attachment_does_not_belong_to_an_available_slot_or_has_incomplete_sources"));
                return false;
            }
            // 同一附件保留蓝图选择，替换后由新附件独立决定模型。
            const auto candidate = [&](std::size_t n) {
                auto entry = entry_for(entries[n], slot);
                if (selected && same_object(*selected, entry)) {
                    entry.appearance_ordinal = selected->appearance_ordinal;
                }
                return entry;
            };
            if (viewmodel && prepare_parts) {
                if (!result.unavailable && index) {
                    chosen.push_back(candidate(static_cast<std::size_t>(index) - 1));
                } else if (selected && !zero(selected->raw) && result.unavailable) {
                    operation_failure = bad("weapon_preview_unresolved", *result.unavailable);
                    return false;
                }
                out.options.attachment_slots.push_back(std::move(result));
                continue;
            }
            result.options.push_back(
                {"0", qcodex::localization::message("message.weapon-editor.no_attachment"), {}, {}});
            for (std::size_t n = 0; n < std::min<std::size_t>(length, max_index[slot]); ++n) {
                if (selections && n + 1 != index) {
                    continue;
                }
                auto entry = candidate(n);
                const auto choice = std::tuple{slot, n, entry.appearance_ordinal};
                if (browser) {
                    if (const auto cached = lookup.options.find(choice); cached != lookup.options.end()) {
                        result.options.push_back(cached->second);
                        continue;
                    }
                }
                composition::WeaponOption option;
                option.id = std::to_string(n + 1);
                option.label =
                    qcodex::localization::message("message.weapon-editor.attachment", {entry.raw.value_or("")});
                if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                    qcodex::asset_readers::ff25::weapons::ResolvedParts resolved;
                    if (!components(weapon,
                            std::span<const SlotReference>(&entry, 1),
                            "Custom preview",
                            false,
                            by_ordinal,
                            catalog,
                            source_id,
                            cache,
                            resolved,
                            read_attempt_1_failure,
                            stop)) {
                        return false;
                    }
                    if (resolved.parts.size() > 1 && resolved.parts[1].name) {
                        option.label = *resolved.parts[1].name;
                    }
                    if (!resolved.ids.empty()) {
                        option.model_asset_ids.assign(resolved.ids.begin() + 1, resolved.ids.end());
                    }
                    return true;
                }()) {
                    const auto &e = read_attempt_1_failure;
                    if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    option.unavailable = e.message;
                }
                if (selections && n + 1 == index && option.unavailable) {
                    operation_failure = diagnostics::Failure{"weapon_preview_unresolved", *option.unavailable};
                    return false;
                }
                if (browser) {
                    lookup.options.emplace(choice, option);
                }
                result.options.push_back(std::move(option));
            }
            if (index) {
                chosen.push_back(candidate(static_cast<std::size_t>(index) - 1));
            }
            out.options.attachment_slots.push_back(std::move(result));
        }
        if (selections) {
            for (const auto &item : *selections) {
                if (std::ranges::none_of(out.options.attachment_slots, [&](const auto &slot) {
                    return slot.id == item.slot;
                })) {
                    operation_failure = bad("invalid_input",
                        qcodex::localization::message("message.weapon-editor.unknown_attachment_slot"));
                    return false;
                }
            }
        }
        if (prepare_parts) {
            qcodex::asset_readers::ff25::weapons::ResolvedParts read_7;
            if (!components(weapon,
                    chosen,
                    "Custom preview",
                    false,
                    by_ordinal,
                    catalog,
                    source_id,
                    cache,
                    read_7,
                    operation_failure,
                    stop,
                    viewmodel)) {
                return false;
            }
            out.parts = std::move(read_7);
        }
        if (verify_inputs && !out.options.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::weapons
