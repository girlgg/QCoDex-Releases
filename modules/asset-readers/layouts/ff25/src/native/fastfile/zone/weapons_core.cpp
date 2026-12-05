#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    bool block(Context &c,
        View v,
        std::size_t slot,
        std::size_t count,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure,
        const Child &child) {
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
        return reference_array(c, v, slot, count, stride, gate, rva, child, false, validation, operation_failure);
    }
    bool counted(Context &c,
        View v,
        std::size_t slot,
        std::size_t at,
        Width width,
        std::size_t stride,
        bool gate,
        diagnostics::Failure &operation_failure,
        std::uint32_t rva,
        const Child &child) {
        std::uint64_t v_field_slot_value;
        if (!c.field<std::uint64_t>(v, slot, v_field_slot_value, operation_failure, rva)) {
            return false;
        }
        if (!v_field_slot_value) {
            return true;
        }

        std::size_t count = 0;
        switch (width) {
        case Width::U8: {
            std::uint8_t read_3;
            if (!c.field<std::uint8_t>(v, at, read_3, operation_failure, rva)) {
                return false;
            }
            count = read_3;
            break;
        }
        case Width::U16: {
            std::uint16_t read_5;
            if (!c.field<std::uint16_t>(v, at, read_5, operation_failure, rva)) {
                return false;
            }
            count = read_5;
            break;
        }
        case Width::U32: {
            std::uint32_t read_7;
            if (!c.field<std::uint32_t>(v, at, read_7, operation_failure, rva)) {
                return false;
            }
            count = read_7;
            break;
        }
        case Width::I32: {
            std::int32_t read_9;
            if (!c.field<std::int32_t>(v, at, read_9, operation_failure, rva)) {
                return false;
            }
            count = static_cast<std::size_t>(static_cast<std::int64_t>(read_9));
            break;
        }
        }
        return block(c, v, slot, count, stride, gate, rva, operation_failure, child);
    }
    bool string(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
        return string_field(c, v, at, rva, operation_failure);
    }
    bool remap(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
        std::uint32_t read_1;
        if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, 0x24da830)) {
            return false;
        }
        static_cast<void>(read_1);
        std::uint32_t read_2;
        if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, at)) {
            return false;
        }
        static_cast<void>(read_2);
        return true;
    }
    bool remap_row(Context &c, View v, diagnostics::Failure &operation_failure) {
        return remap(c, v, 0, operation_failure);
    }
    bool asset_56(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.asset_pointer(v, 0, 56, 0x1dd9270, operation_failure);
    }
    bool attachment_variant(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.asset_pointer(v, 8, 279, 0x1df2840, operation_failure);
    }
    namespace {
        bool property_union(Context &, View, std::size_t, std::size_t, diagnostics::Failure &operation_failure);
        bool property_object(Context &, View, diagnostics::Failure &operation_failure);
        bool property_entry_array(Context &, View, diagnostics::Failure &operation_failure);
        bool property_entry(Context &, View, diagnostics::Failure &operation_failure);
        bool property_value(Context &c, View v, diagnostics::Failure &operation_failure) {
            return property_union(c, v, 0, 8, operation_failure);
        }
        bool property_string(Context &c, View v, diagnostics::Failure &operation_failure) {
            return string(c, v, 0, 0x1ea2130, operation_failure);
        }
        bool property_string16(Context &c, View v, diagnostics::Failure &operation_failure) {
            return block(c, v, 0, 1, 16, true, 0x1ea2030, operation_failure, property_string);
        }
        bool property_string24(Context &c, View v, diagnostics::Failure &operation_failure) {
            return block(c, v, 0, 1, 16, true, 0x1ea2320, operation_failure, property_string);
        }
        bool property_pointer(Context &c, View v, diagnostics::Failure &operation_failure) {
            return block(c, v, 0, 1, 32, true, 0x1ea3190, operation_failure, properties);
        }
        bool property_union(
            Context &c, View row, std::size_t tag_at, std::size_t value_at, diagnostics::Failure &operation_failure) {
            return c.with_recursion(0x1ea3500, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t tag;
                if (!c.field<std::uint8_t>(row, tag_at, tag, operation_failure, 0x1ea3500)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View value;
                if (!c.subview(row, value_at, 8, value, operation_failure, 0x1ea3500)) {
                    return false;
                }
                switch (tag) {
                case 5: {
                    if (!block(c, value, 0, 1, 16, true, 0x1ea3500, operation_failure, property_string)) {
                        return false;
                    }

                    break;
                }
                case 6: {
                }
                case 7: {
                    if (!block(c, value, 0, 1, 32, true, 0x1ea3500, operation_failure, properties)) {
                        return false;
                    }

                    break;
                }
                case 8: {
                    if (!block(c, value, 0, 1, 32, true, 0x1ea3500, operation_failure, property_object)) {
                        return false;
                    }

                    break;
                }
                case 9: {
                }
                case 18: {
                    if (!block(c, value, 0, 1, 24, false, 0x1ea3500, operation_failure, property_string24)) {
                        return false;
                    }

                    break;
                }
                case 10: {
                    if (!block(c, value, 0, 1, 16, true, 0x1ea3500, operation_failure, property_string16)) {
                        return false;
                    }

                    break;
                }
                default: {
                    break;
                }
                }

                return true;
            }, operation_failure);
        }
        bool property_object(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 0, read_1, operation_failure, 0x1ea3190)) {
                return false;
            }
            const Child child = read_1 == 6 ? Child{property_pointer} : Child{};
            if (!counted(c, v, 8, 24, Width::U32, 8, true, operation_failure, 0x1ea3190, child)) {
                return false;
            }

            return counted(c, v, 16, 28, Width::U32, 24, true, operation_failure, 0x1ea3190, property_entry_array);
        }
        bool property_entry_array(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 16, Width::U32, 56, true, operation_failure, 0x1ea28d0, property_entry);
        }
        bool property_entry(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 28, Width::U32, 16, true, operation_failure, 0x1ea2520, property_value)) {
                return false;
            }

            if (!counted(c, v, 16, 32, Width::U32, 8, true, operation_failure, 0x1ea2520, {})) {
                return false;
            }

            if (!counted(c, v, 0, 24, Width::U32, 4, true, operation_failure, 0x1ea2520, {})) {
                return false;
            }

            return property_union(c, v, 40, 48, operation_failure);
        }
    } // namespace
    bool properties(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.with_recursion(0x1ea2a60, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!counted(c, v, 0, 24, Width::U32, 8, true, operation_failure, 0x1ea2a60, {})) {
                return false;
            }
            if (!counted(c, v, 8, 24, Width::U32, 8, true, operation_failure, 0x1ea2a60, {})) {
                return false;
            }
            return counted(c, v, 16, 24, Width::U32, 16, true, operation_failure, 0x1ea2a60, property_value);
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool weapons_supports(std::uint32_t kind) {
        return kind == 56 || kind == 57 || kind == 157 || kind == 158 || kind == 246;
    }
    bool walk_weapons(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        if (kind == 246) {
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(56, read_1, operation_failure, 0x1f88fb0, 0)) {
                return false;
            }
            const auto [v, recurse] = read_1;
            if (recurse) {
                if (!c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 8, 8, 0x1e47990, operation_failure);
                }, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        const bool inline_metadata = kind == 57 && c.alternative(WireLayout::weapon_inline_metadata);
        const bool weapon_root5776 = inline_metadata && c.alternative(WireLayout::weapon_root5776);
        const bool compact_metadata =
            inline_metadata && !weapon_root5776 && c.alternative(WireLayout::weapon_compact_metadata);
        const bool expanded_metadata = inline_metadata && !weapon_root5776 && !compact_metadata &&
            c.alternative(WireLayout::weapon_expanded_metadata);
        const bool compact_attachment = kind == 56 && c.alternative(WireLayout::compact_attachment);
        const bool attachment_root1784 = compact_attachment && c.alternative(WireLayout::attachment_root1784);
        const bool current_attachment =
            compact_attachment && !attachment_root1784 && c.alternative(WireLayout::attachment_root1776);
        const bool inline_attachment_scalars = compact_attachment && !attachment_root1784 && !current_attachment &&
            c.alternative(WireLayout::attachment_inline_scalars);
        const bool expanded_blueprint = kind == 158 && c.alternative(WireLayout::attachment_blueprint);
        const bool blueprint_arrays = kind == 157 && c.alternative(WireLayout::blueprint_attachment_arrays);
        const bool blueprint_root560 = blueprint_arrays && c.alternative(WireLayout::blueprint_root560);
        const bool current_blueprint =
            blueprint_arrays && !blueprint_root560 && c.alternative(WireLayout::blueprint_root536);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
        if (!c.read(kind == 56    ? (attachment_root1784                ? 0x6f8
                                            : current_attachment        ? 0x6f0
                                            : inline_attachment_scalars ? 0x9f8
                                            : compact_attachment        ? 0x7f0
                                                                        : 0x9f0)
                    : kind == 57  ? (weapon_root5776            ? 0x1690
                                            : compact_metadata  ? 0x1710
                                            : expanded_metadata ? 0x1760
                                            : inline_metadata   ? 0x1728
                                                                : 0x538)
                    : kind == 157 ? (blueprint_root560          ? 0x230
                                            : current_blueprint ? 0x218
                                            : blueprint_arrays  ? 0x210
                                                                : 0x200)
                                  : (expanded_blueprint ? 0x1b8 : 0x1a8),
                read_2,
                operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_2;
        if (!recurse) {
            return true;
        }
        switch (kind) {
        case 56: {
            if (compact_attachment) {
                if (!weapon::body_compact_attachment(c, v, operation_failure)) {
                    return false;
                }

            } else if (!weapon::body_1efa450(c, v, operation_failure)) {
                return false;
            }
            break;
        }
        case 57: {
            if (inline_metadata) {
                if (!weapon::body_inline_metadata(c, v, operation_failure)) {
                    return false;
                }

            } else if (!weapon::body_1efc910(c, v, operation_failure)) {
                return false;
            }
            break;
        }
        case 157: {
            if (blueprint_arrays) {
                if (!weapon::body_blueprint_attachment_arrays(c, v, operation_failure)) {
                    return false;
                }

            } else if (!weapon::body_1efc210(c, v, operation_failure)) {
                return false;
            }
            break;
        }
        case 158: {
            if (!weapon::body_1de4e50(c, v, operation_failure)) {
                return false;
            }

            break;
        }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
