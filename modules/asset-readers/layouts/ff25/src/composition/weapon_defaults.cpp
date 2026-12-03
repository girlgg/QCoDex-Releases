#include <qcodex/localization/message.hpp>
// Defaults follow native packed field widths.
#include "weapons.hpp"
namespace qcodex::asset_readers::ff25::weapons {
    bool defaults(const WeaponRecord &weapon, std::vector<SlotReference> &output, diagnostics::Failure &failure) {
        const auto fail = [](localization::Text message) -> diagnostics::Failure {
            return {"weapon_default_unresolved", std::move(message)};
        };
        if (weapon.kind != 57 || !weapon.weapon) {
            failure = fail(
                localization::message("message.weapon-defaults.default_configuration_source_is_not_a_weapon_record"));
            return false;
        }
        std::array<const SlotReference *, 17> fixed{};
        std::array<const AttachmentArray *, 17> arrays{};
        const auto ordered = [&](const auto &rows, auto &slots) {
            if (rows.size() != 17) {
                failure = fail(localization::message(
                    "message.weapon-defaults.weapon_default_configuration_has_incomplete_slot_records"));
                return false;
            }
            for (const auto &row : rows) {
                const std::optional<std::uint64_t> index = row.slot;
                if (!index || *index >= 17) {
                    failure =
                        fail(localization::message("message.weapon-defaults.invalid_default_configuration_slot_index"));
                    return false;
                }
                auto &slot = slots[static_cast<std::size_t>(*index)];
                if (slot) {
                    failure =
                        fail(localization::message("message.weapon-defaults.duplicate_default_configuration_slot"));
                    return false;
                }
                slot = &row;
            }
            return true;
        };
        if (!ordered(weapon.weapon->default_attachments, fixed) || !ordered(weapon.weapon->attachment_arrays, arrays)) {
            return false;
        }
        const auto reference = [&](const std::optional<std::string> &value, std::uint64_t &decoded) {
            const auto result = raw(value);
            if (!result) {
                failure = fail(
                    localization::message("message.weapon-defaults.invalid_native_reference_in_default_configuration"));
                return false;
            }
            decoded = *result;
            return true;
        };
        std::vector<SlotReference> result;
        for (std::size_t slot = 0; slot < 17; ++slot) {
            std::uint64_t fixed_reference;
            if (!reference(fixed[slot]->raw, fixed_reference)) {
                return false;
            }
            if (fixed_reference == 0) {
                continue;
            }
            if (!require_slot_reference(*fixed[slot], failure)) {
                return false;
            }
            const auto &array = *arrays[slot];
            const auto count = array.count;
            if ((count & 0xffff) == 0) {
                continue;
            }
            std::uint64_t array_reference;
            if (!reference(array.reference, array_reference)) {
                return false;
            }
            if (array_reference == 0) {
                continue;
            }
            const auto &rows = array.entries;
            if (rows.size() != count) {
                failure = fail(
                    localization::message("message.weapon-defaults.default_attachment_array_was_not_read_completely"));
                return false;
            }
            std::optional<std::size_t> selected;
            for (std::size_t index = 0; index < (count & 0xffff); ++index) {
                if (rows[index].index != index) {
                    failure =
                        fail(localization::message("message.weapon-defaults.invalid_default_attachment_array_order"));
                    return false;
                }
                bool same = false;
                for (const auto &left : fixed[slot]->target_occurrences) {
                    for (const auto &right : rows[index].target_occurrences) {
                        if (left.object_id == right.object_id) {
                            same = true;
                        }
                    }
                }
                if (same) {
                    selected = index;
                    break;
                }
            }
            if (!selected) {
                for (const auto &candidate : rows) {
                    if (!require_slot_reference(candidate, failure)) {
                        return false;
                    }
                }
                continue;
            }
            if (!require_slot_reference(rows[*selected], failure)) {
                return false;
            }
            if (*selected + 1 > max_index[slot]) {
                failure = fail(localization::message(
                    "message.weapon-defaults.default_attachment_index_cannot_be_represented_by_the_native_configuration_field"));
                return false;
            }
            auto value = rows[*selected];
            value.slot = slot;
            value.target_kind = 56;
            value.selected_index = *selected + 1;
            value.offset = fixed[slot]->offset;
            result.push_back(std::move(value));
        }
        output = std::move(result);
        return true;
    }
}
