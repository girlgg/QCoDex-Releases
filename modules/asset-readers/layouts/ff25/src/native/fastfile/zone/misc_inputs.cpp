#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "weapons.hpp"
#include <limits>
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        template<class F>
        bool misc_reference(Context &c,
            View v,
            std::size_t slot,
            bool gate,
            std::uint32_t rva,
            F &&body,
            diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
                return false;
            }

            Reference ref;
            if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate)) {
                return false;
            }
            if (gate && !ref.inline_data) {
                return true;
            }
            if (!body(c, ref, operation_failure)) {
                return false;
            }

            return c.finish_reference(ref, operation_failure);
        }
        bool raw(Context &c,
            View v,
            std::size_t slot,
            std::size_t size,
            bool gate,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva) {
            return misc_reference(c,
                v,
                slot,
                gate,
                rva,
                [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::pair<View, bool> read_1;
                if (!c.read(size, read_1, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_1;
                static_cast<void>(recurse);
                if (View validated_view; !c.bind_reference(ref, data, validated_view, operation_failure)) {
                    return false;
                }
                return true;
            },
                operation_failure);
        }
        bool sixteen_rows(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::uint32_t rva,
            std::uint32_t child_rva,
            diagnostics::Failure &operation_failure) {
            return misc_reference(c,
                v,
                slot,
                true,
                rva,
                [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, at, count, operation_failure, rva)) {
                    return false;
                }
                std::size_t read_1;
                if (!c.checked_size(count, 16, read_1, operation_failure, child_rva, at)) {
                    return false;
                }
                std::pair<View, bool> read_2;
                if (!c.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_2;
                View rows;
                if (!c.bind_reference(ref, data, rows, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t i = 0; i < count; ++i) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        View row;
                        if (!c.subview(rows, i * 16, 16, row, operation_failure, child_rva)) {
                            return false;
                        }
                        // The source reads this count before the row's pointer guard.
                        std::uint32_t read_3;
                        if (!c.field<std::uint32_t>(row, 8, read_3, operation_failure, child_rva)) {
                            return false;
                        }
                        const auto size = std::size_t(read_3) << 3;
                        if (!raw(c, row, 0, size, false, operation_failure, child_rva)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
        }
        bool data_rows(Context &c, View v, std::size_t count, diagnostics::Failure &operation_failure) {
            const auto size = count * std::size_t{40};
            return misc_reference(c,
                v,
                24,
                false,
                0x1e602a0,
                [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::pair<View, bool> read_1;
                if (!c.read(size, read_1, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_1;
                View rows;
                if (!c.bind_reference(ref, data, rows, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t i = 0; i < count; ++i) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        if (i > std::numeric_limits<std::size_t>::max() / 40) {
                            operation_failure = c.failure(0x1e606f0,
                                0,
                                "invalid_input",
                                qcodex::localization::message("message.misc-inputs.row_offset_overflow"));
                            return false;
                        }
                        View row;
                        if (!c.subview(rows, i * 40, 40, row, operation_failure, 0x1e606f0)) {
                            return false;
                        }
                        std::uint64_t bytes;
                        if (!c.field<std::uint64_t>(row, 24, bytes, operation_failure, 0x1e606f0)) {
                            return false;
                        }
                        if (!raw(c, row, 32, bytes, false, operation_failure, 0x1e606f0)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
        }
        bool omnvar_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t count;
            if (!c.field<std::uint64_t>(v, 8, count, operation_failure, 0x1e7c7c0)) {
                return false;
            }
            return misc_reference(c,
                v,
                16,
                false,
                0x1e7c7c0,
                [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::pair<View, bool> read_1;
                if (!c.read(count * std::uint64_t{8}, read_1, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_1;
                View rows;
                if (!c.bind_reference(ref, data, rows, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t i = 0; i < count; ++i) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        if (i > std::numeric_limits<std::size_t>::max() / 8) {
                            operation_failure = c.failure(0x1e7c7c0,
                                0,
                                "invalid_input",
                                qcodex::localization::message("message.misc-inputs.row_offset_overflow"));
                            return false;
                        }
                        View read_2;
                        if (!c.subview(rows, i * 8, 8, read_2, operation_failure, 0x1e7c7c0)) {
                            return false;
                        }
                        if (!c.asset_pointer(read_2, 0, 347, 0x1e7bf10, operation_failure)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
        }
        bool text_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            return misc_reference(c,
                v,
                16,
                true,
                0x1e56f70,
                [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, 8, count, operation_failure, 0x1e56f70)) {
                    return false;
                }
                std::size_t read_1;
                if (!c.checked_size(count, 8, read_1, operation_failure, 0x1e07a10, 8)) {
                    return false;
                }
                std::pair<View, bool> read_2;
                if (!c.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_2;
                View rows;
                if (!c.bind_reference(ref, data, rows, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t i = 0; i < count; ++i) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        View read_3;
                        if (!c.subview(rows, i * 8, 8, read_3, operation_failure, 0x1e07a10)) {
                            return false;
                        }
                        if (!string_field(c, read_3, 0, 0x1e07a10, operation_failure)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{247, 32},
            {248, 24},
            {343, 40},
            {344, 32},
            {346, 32},
            {347, 48},
            {355, 24},
            {358, 24},
            {389, 56},
            {391, 24},
            {393, 64},
            {412, 16},
            {304, 96},
            {378, 32},
            {370, 104}};
    } // namespace
    bool misc_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_misc_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.misc-inputs.misc_input_reader_has_not_been_migrated"));
            return false;
        }
        std::pair<View, bool> read_1;
        const auto size = kind == 370 && c.alternative(WireLayout::perk_root232) ? 232
            : kind == 370 && c.alternative(WireLayout::perk) ? 208 : it->size;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 247: {
                if (!sixteen_rows(c, v, 16, 24, 0x1e6aa80, 0x1e6ac10, operation_failure)) {
                    return false;
                }

                break;
            }
            case 248: {
                if (!sixteen_rows(c, v, 8, 16, 0x1e6e3e0, 0x1e6e570, operation_failure)) {
                    return false;
                }

                break;
            }
            case 343: {

                std::int32_t data_layout_selector;
                if (!c.field<std::int32_t>(v, 8, data_layout_selector, operation_failure, 0x1e602a0)) {
                    return false;
                }
                switch (data_layout_selector) {
                case 0: {
                    std::uint64_t read_7;
                    if (!c.field<std::uint64_t>(v, 16, read_7, operation_failure, 0x1e602a0)) {
                        return false;
                    }
                    if (!raw(c, v, 24, read_7, false, operation_failure, 0x1e602a0)) {
                        return false;
                    }

                    break;
                }
                case 1: {
                    std::uint64_t read_9;
                    if (!c.field<std::uint64_t>(v, 16, read_9, operation_failure, 0x1e602a0)) {
                        return false;
                    }
                    if (!data_rows(c, v, read_9, operation_failure)) {
                        return false;
                    }

                    break;
                }
                default: {
                    break;
                }
                }

                break;
            }
            case 344: {
                for (const auto [slot, at, stride] : {std::tuple{8, 24, 16}, std::tuple{16, 28, 8}}) {
                    if (!misc_reference(c,
                            v,
                            slot,
                            true,
                            0x1dd8b90,
                            [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                        std::uint32_t count;
                        if (!c.field<std::uint32_t>(v, at, count, operation_failure, 0x1dd8b90)) {
                            return false;
                        }
                        std::size_t read_1;
                        if (!c.checked_size(count, stride, read_1, operation_failure, 0x1dd8b90, at)) {
                            return false;
                        }
                        std::pair<View, bool> read_2;
                        if (!c.read(read_1, read_2, operation_failure)) {
                            return false;
                        }
                        const auto [data, child] = read_2;
                        static_cast<void>(child);
                        if (View validated_view; !c.bind_reference(ref, data, validated_view, operation_failure)) {
                            return false;
                        }

                        return true;
                    },
                            operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 346: {
                std::uint64_t read_12;
                if (!c.field<std::uint64_t>(v, 8, read_12, operation_failure, 0x1e55bd0)) {
                    return false;
                }
                if (!raw(c, v, 16, read_12 * std::uint64_t{24}, false, operation_failure, 0x1e55bd0)) {
                    return false;
                }

                break;
            }
            case 347: {
                for (const auto at : {16, 24, 32}) {
                    if (!string_field(c, v, at, 0x1e7c170, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 355: {
                if (!omnvar_rows(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 358: {
                if (!misc_reference(c,
                        v,
                        16,
                        true,
                        0x1f1bff0,
                        [&](Context &c, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                    std::int32_t count;
                    if (!c.field<std::int32_t>(v, 8, count, operation_failure, 0x1f1bff0)) {
                        return false;
                    }
                    if (count < 0) {
                        operation_failure = c.failure(0x1f1bff0,
                            8,
                            "invalid_input",
                            qcodex::localization::message("message.misc-inputs.negative_signed_raw_array_count"));
                        return false;
                    }
                    std::size_t read_1;
                    if (!c.checked_size(static_cast<std::size_t>(count), 3, read_1, operation_failure, 0x1f1bff0, 8)) {
                        return false;
                    }
                    std::pair<View, bool> read_2;
                    if (!c.read(read_1, read_2, operation_failure)) {
                        return false;
                    }
                    const auto [data, child] = read_2;
                    static_cast<void>(child);
                    if (View validated_view; !c.bind_reference(ref, data, validated_view, operation_failure)) {
                        return false;
                    }

                    return true;
                },
                        operation_failure)) {
                    return false;
                }

                break;
            }
            case 389: {
                if (!string_field(c, v, 8, 0x1e9f3c0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 391: {
                if (!text_rows(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 393: {
                View read_14;
                if (!c.subview(v, 8, 16, read_14, operation_failure, 0x1ebdb80)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_14, operation_failure)) {
                    return false;
                }

                break;
            }
            case 412: {
                if (!c.asset_pointer(v, 8, 411, 0x1ed1e90, operation_failure)) {
                    return false;
                }

                break;
            }
            case 304: {
                for (std::size_t at = 8; at <= 80; at += 8) {
                    if (!c.asset_pointer(v, at, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 378: {

                std::uint64_t string_array_token;
                if (!c.field<std::uint64_t>(v, 16, string_array_token, operation_failure, 0x1e1bca0)) {
                    return false;
                }
                if (string_array_token) {
                    std::uint32_t read_17;
                    if (!c.field<std::uint32_t>(v, 12, read_17, operation_failure, 0x1e1bca0)) {
                        return false;
                    }
                    std::optional<View> operation_checked;
                    if (!reference_array(c,
                            v,
                            16,
                            read_17,
                            8,
                            false,
                            0x1e1bca0,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return string_field(c, row, 0, 0x1e07a10, operation_failure);
                    },
                            false,
                            operation_checked,
                            operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 370: {
                View read_20;
                if (!c.subview(v, 8, 32, read_20, operation_failure, 0x1f00000)) {
                    return false;
                }
                if (!read_feature_data_array(c, read_20, operation_failure)) {
                    return false;
                }

                if (v.size == 232) {
                    for (const auto at : {40, 48, 56}) {
                        if (!c.asset_pointer(v, at, 318, 0x1e67cf0, operation_failure)) {
                            return false;
                        }
                    }
                } else if (v.size == 208) {
                    if (!c.asset_pointer(v, 96, 318, 0x1e67cf0, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 120, 318, 0x1e67cf0, operation_failure)) {
                        return false;
                    }

                } else if (!c.asset_pointer(v, 64, 318, 0x1dfd9e0, operation_failure)) {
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
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
