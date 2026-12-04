#include <qcodex/localization/message.hpp>
#include "animation.hpp"
#include "auxiliary.hpp"
#include "weapons.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation {
    bool ref_block(Context &c,
        View v,
        std::size_t at,
        std::size_t count,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure,
        const Child &child) {
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
        return reference_array(c, v, at, count, stride, gate, rva, child, true, validation, operation_failure);
    }
    bool asset_pointer(Context &c,
        View v,
        std::size_t at,
        std::uint32_t kind,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure) {
        return c.asset_pointer(v, at, kind, rva, operation_failure);
    }
    bool embedded(Context &c,
        View v,
        std::size_t at,
        std::size_t size,
        std::uint32_t rva,
        const Child &child,
        diagnostics::Failure &operation_failure) {
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!c.subview(v, at, size, read_1, operation_failure, rva)) {
            return false;
        }
        return child(c, read_1, operation_failure);
    }
    bool script_remap(Context &c, View v, diagnostics::Failure &operation_failure) {
        std::uint32_t read_1;
        if (!c.field<std::uint32_t>(v, 0, read_1, operation_failure, 0x24da830)) {
            return false;
        }
        static_cast<void>(read_1);
        std::uint32_t read_2;
        if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, 0)) {
            return false;
        }
        static_cast<void>(read_2);
        return true;
    }
    bool remap_at(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
        return embedded(c, v, at, 4, 0x24da830, script_remap, operation_failure);
    }
    bool asset267(Context &c, View v, diagnostics::Failure &operation_failure) {
        return c.asset_pointer(v, 0, 267, 0x1f1f300, operation_failure);
    }
    bool water_array(Context &c,
        View v,
        Width width,
        std::size_t slot,
        std::size_t at,
        std::size_t stride,
        bool gate,
        std::uint32_t rva,
        const Child &child,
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

        qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
        if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate)) {
            return false;
        }
        if (gate && !ref.inline_data) {
            return true;
        }
        std::size_t count = 0;
        switch (width) {
        case Width::U8: {
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, at, read_2, operation_failure, rva)) {
                return false;
            }
            count = read_2;
            break;
        }
        case Width::U16: {
            std::uint16_t read_4;
            if (!c.field<std::uint16_t>(v, at, read_4, operation_failure, rva)) {
                return false;
            }
            count = read_4;
            break;
        }
        case Width::U32: {
            std::uint32_t read_6;
            if (!c.field<std::uint32_t>(v, at, read_6, operation_failure, rva)) {
                return false;
            }
            count = read_6;
            break;
        }
        case Width::I32: {
            std::int32_t n;
            if (!c.field<std::int32_t>(v, at, n, operation_failure, rva)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(rva,
                    at,
                    "invalid_input",
                    qcodex::localization::message("message.animation.negative_signed_xanim_array_count"));
                return false;
            }
            count = static_cast<std::size_t>(n);
            break;
        }
        }
        std::size_t read_7;
        if (!c.checked_size(count, stride, read_7, operation_failure, rva, at)) {
            return false;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_8;
        if (!c.read(read_7, read_8, operation_failure)) {
            return false;
        }
        const auto [data, recurse] = read_8;
        qcodex::asset_readers::ff25::native::fastfile::zone::View rows;
        if (!c.bind_reference(ref, data, rows, operation_failure)) {
            return false;
        }
        if (recurse && child) {
            for (std::size_t i = 0; i < count; ++i) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_9;
                if (!c.subview(rows, i * stride, stride, read_9, operation_failure, rva)) {
                    return false;
                }
                if (!child(c, read_9, operation_failure)) {
                    return false;
                }
            }
        }
        return c.finish_reference(ref, operation_failure);
    }
    bool water_1f1e6a0(Context &c, View v, diagnostics::Failure &operation_failure) {
        return water_array(c,
            v,
            Width::U8,
            0,
            14,
            16,
            true,
            0x1f1e6a0,
            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(row, 8, read_1, operation_failure, 0x1f1e6a0)) {
                return false;
            }
            if (read_1 == 2) {
                if (!script_remap(c, row, operation_failure)) {
                    return false;
                }
            }

            return true;
        },
            operation_failure);
    }
    bool water_union(Context &c, View v, diagnostics::Failure &operation_failure) {
        std::uint32_t tag;
        if (!c.field<std::uint32_t>(v, 0, tag, operation_failure, 0x1f202a0)) {
            return false;
        }
        // These branches have identical embedded wire effects in both readers.
        if (tag == 0) {
            return ref_block(c, v, 8, 1, 24, true, 0x1f202a0, operation_failure, {});
        }
        if (tag == 1) {
            return ref_block(c, v, 8, 1, 28, true, 0x1f202a0, operation_failure, {});
        }
        if (tag == 2) {
            return ref_block(c, v, 8, 1, 9, true, 0x1f202a0, operation_failure, {});
        }
        if (tag == 6 || tag == 7) {
            return ref_block(c, v, 8, 1, 32, true, 0x1f202a0, operation_failure, water_1f20a30);
        }
        if (tag == 3 || tag == 5 || tag == 20 || tag > 20) {
            return true;
        }
        std::uint64_t v_field_8_value;
        if (!c.field<std::uint64_t>(v, 8, v_field_8_value, operation_failure, 0x1f9b430)) {
            return false;
        }
        if (!v_field_8_value) {
            return true;
        }
        if (tag == 4) {
            // MP 01DDE7D7 读取 24 B，再于 01DDEAA5 重映射行首的原标识。
            const bool expanded = c.alternative(WireLayout::xanim_event_expanded_mp);
            return ref_block(c, v, 8, 1, expanded ? 24 : 12, false, 0x1f202a0, operation_failure, script_remap);
        }

        struct Body {
            std::size_t size;
            bool (*read)(Context &, View, diagnostics::Failure &) = nullptr;
        };
        const auto body = [&](bool current) -> Body {
            if (current) {
                switch (tag) {
                case 9:
                    return {32, water_1f20a30};
                case 8:
                case 10:
                    return {24, water_1f20bb0};
                case 11:
                case 12:
                    return {48, water_1f20d60};
                case 13:
                case 17:
                    return {40};
                case 16:
                    return {88, water_1f9c4c0};
                case 18:
                    return {4, script_remap};
                default:
                    return {0};
                }
            }
            switch (tag) {
            case 11:
                return {32, water_1f20a30};
            case 9:
            case 13:
                return {24, water_1f20bb0};
            case 14:
            case 15:
                return {48, water_1f20d60};
            case 16:
            case 19:
                return {40};
            default:
                return {0};
            }
        };
        const auto original = body(false), alternate = body(true);
        Body expanded{};
        if (tag == 8 || tag == 10) {
            expanded = {32, read_xanim_expanded_event_rows};
        } else if (tag == 16) {
            expanded = {96, read_xanim_expanded_event_config};
        }
        const auto select_body = [&] {
            if (expanded.size && c.alternative(WireLayout::xanim_event_expanded_mp)) {
                return expanded;
            }
            if (c.alternative(WireLayout::xanim_graph)) {
                return alternate;
            }
            // MP 01DDE590 的事件表也用于 144 字节状态根。例如选择项 13 是不带子表的 40 字节块。
            if (!expanded.size && c.kind == 267 && c.alternative(WireLayout::xanim_event_expanded_mp)) {
                return alternate;
            }
            return original;
        };
        if (original.size && alternate.size) {
            // Both native recipes admit the same gated reference. A pooled value
            // reuses its verified object without decoding a body, so it supplies no
            // evidence for either serialized layout. Select only on the inline path.
            Body selected{};
            return auxiliary::deferred_visit(c,
                v,
                8,
                true,
                0x1f9b430,
                [&](Context &,
                    auxiliary::ExtentValue &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                selected = select_body();
                operation_output = auxiliary::ExtentValue{1, selected.size};
                return true;
            },
                [&](Context &c, View value, std::size_t, std::size_t, diagnostics::Failure &operation_failure) -> bool {
                if (selected.read) {
                    if (!selected.read(c, value, operation_failure)) {
                        return false;
                    }
                }
                return true;
            },
                operation_failure);
        }
        // Here one native variant is a scalar notification with no reference read.
        const auto selected = select_body();
        if (selected.size) {
            if (!ref_block(c,
                    v,
                    8,
                    1,
                    selected.size,
                    true,
                    0x1f9b430,
                    operation_failure,
                    selected.read ? Child{selected.read} : Child{})) {
                return false;
            }
        }

        return true;
    }

    namespace {
        // Feature/provider counts are read before begin_reference. The variants'
        // water_array above deliberately evaluates them after its inline gate.
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            Width width = Width::U32) {

            std::uint64_t slot_presence_value;
            if (!c.field<std::uint64_t>(v, slot, slot_presence_value, operation_failure, rva)) {
                return false;
            }
            if (!slot_presence_value) {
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
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !reference_array(
                    c, v, slot, count, stride, gate, rva, child, false, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool event40(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 8, 6, 0x1df0a90, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 24, 215, 0x1ea6a30, operation_failure);
        }
        bool event48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 16, 6, 0x1df0a90, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 32, 215, 0x1ea6a30, operation_failure);
        }
        bool event_variant(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            const auto typed = [&](std::initializer_list<std::size_t> slots,
                                   diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : slots) {
                    if (!c.asset_pointer(v, at, 242, 0x1f14c00, operation_failure)) {
                        return false;
                    }
                }
                return true;
            };
            const auto rows40 =
                [&](std::size_t at, std::size_t count, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, at, count, 40, false, rva, operation_failure, event40);
            };
            switch (rva) {
            case 0x1f14a20: {
                if (!typed({16, 40, 80, 104, 128, 152, 176, 200}, operation_failure)) {
                    return false;
                }

                if (!rows40(240, 232, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f15070: {
                if (!typed({16, 40, 152}, operation_failure)) {
                    return false;
                }

                if (!rows40(200, 192, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f15d00: {
                if (!typed({40}, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f15e00: {
                if (!typed({24, 48, 72}, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 88, 80, 4, false, rva, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 104, 96, 48, false, rva, operation_failure, event48)) {
                    return false;
                }

                break;
            }
            case 0x1f19bd0: {
                if (!typed({24, 48, 72}, operation_failure)) {
                    return false;
                }

                if (!rows40(104, 96, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16230: {
                if (!typed({32, 56, 80, 96}, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 112, 104, 4, false, rva, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 128, 120, 4, false, rva, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 144, 136, 48, false, rva, operation_failure, event48)) {
                    return false;
                }

                if (!counted(c, v, 160, 152, 12, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f19a00: {
                if (!typed({8}, operation_failure)) {
                    return false;
                }

                if (!rows40(64, 56, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f15450: {
            }
            case 0x1f17130: {
                if (!rows40(40, 32, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16750: {
                if (!rows40(8, 0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16db0: {
                if (!rows40(48, 40, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16f70: {
                if (!rows40(24, 16, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f185b0: {
                if (!rows40(168, 160, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f18cc0: {
                if (!rows40(128, 124, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16910: {
            }
            case 0x1f19ef0: {
                if (!counted(c, v, 8, 0, 8, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f16bb0: {
                if (!counted(c, v, 16, 8, 8, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f183b0: {
                if (!counted(c, v, 80, 32, 8, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f17540: {
                if (!c.asset_pointer(v, 0, 133, 0x1e7ce00, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f17780: {
                if (!c.asset_pointer(v, 0, 133, 0x1e7ce00, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 24, 16, 32, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f17c10: {
                if (!c.asset_pointer(v, 0, 312, 0x1e50f80, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f18170: {
                if (!c.asset_pointer(v, 0, 301, 0x1e527d0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f18b40: {
                if (!c.asset_pointer(v, 0, 166, 0x1e74e60, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 56, 99, 0x1ead580, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 64, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f18fd0: {
                if (!counted(c, v, 8, 0, 8, false, rva, operation_failure)) {
                    return false;
                }

                if (!rows40(64, 56, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f191f0: {
                if (!c.asset_pointer(v, 0, 137, 0x1eede40, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 72, 64, 8, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1f195a0: {
            }
            case 0x1f197d0: {
                if (!c.asset_pointer(v, 24, 99, 0x1ead580, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 32, rva, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 64, 56, 40, true, rva, operation_failure, event40)) {
                    return false;
                }

                break;
            }
            case 0x1f1a0f0: {
            }
            case 0x1f1a340: {
                if (!c.asset_pointer(v, 16, 242, 0x1f14c00, operation_failure)) {
                    return false;
                }

                const bool first = rva == 0x1f1a0f0;
                const std::size_t asset = first ? 32 : 72, text = first ? 40 : 80, script = first ? 48 : 88,
                                  events = first ? 56 : 96, count = first ? 52 : 92;
                if (!c.asset_pointer(v, asset, 99, 0x1ead580, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, text, rva, operation_failure)) {
                    return false;
                }

                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(v, script, read_3, operation_failure, rva)) {
                    return false;
                }
                static_cast<void>(read_3);
                std::uint32_t read_4;
                if (!c.physical<std::uint32_t>(read_4, operation_failure, 0x24da830, script)) {
                    return false;
                }
                static_cast<void>(read_4);
                if (!counted(c, v, events, count, 40, true, rva, operation_failure, event40)) {
                    return false;
                }

                break;
            }
            default: {
                operation_failure = c.failure(rva,
                    0,
                    "semantic_unknown",
                    qcodex::localization::message("message.animation.event_union_helper_has_not_been_translated"));
                return false;
            }
            }

            return true;
        }
        bool node215(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 24, 133, 0x1e7ce00, operation_failure)) {
                return false;
            }

            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1f143e0)) {
                return false;
            }
            const auto rva = event_rva(read_1);
            if (rva) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 40, 384, read_2, operation_failure, 0x1f143e0)) {
                    return false;
                }
                if (!event_variant(c, read_2, rva, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool tree_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 8, 237, 0x1f1d2f0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 24, 6, 0x1df0a90, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 40, 215, 0x1ea6a30, operation_failure);
        }
        bool batch357(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!c.subview(v, 8, v.size - 8, row, operation_failure, 0x1e511e0)) {
                return false;
            }
            if (!counted(c,
                    row,
                    0,
                    24,
                    16,
                    false,
                    0x1e51e30,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, 0, 10, 8, false, 0x1e52000, operation_failure, {}, Width::U16);
            },
                    Width::U8)) {
                return false;
            }
            if (!counted(c, row, 8, 25, 1, false, 0x1e51e30, operation_failure, {}, Width::U8)) {
                return false;
            }

            return counted(c, row, 16, 26, 8, false, 0x1e51e30, operation_failure, {}, Width::U8);
        }
        bool batch253(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (v.size == 40) {
                // MP 01d73590 / 01fa1370：根先读 96 字节定长行，再读 56 字节引用行。
                if (!counted(c, v, 8, 16, 96, false, 0x1d73670, operation_failure)) {
                    return false;
                }
                return counted(c, v, 24, 32, 56, false, 0x1d736e1, operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        // MP 01d73913–01d7397d：原引用槽 +0x20 与 200 字节子行。
                        return c.asset_pointer(row, 32, 393, 0x1d730c0, operation_failure) &&
                            counted(c, row, 40, 48, 200, false, 0x1d7396b, operation_failure);
                    });
            }
            return counted(c,
                v,
                8,
                16,
                160,
                false,
                0x1ebe020,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View v;
                if (!c.subview(row, 104, 56, v, operation_failure, 0x1ebe020)) {
                    return false;
                }
                if (!c.asset_pointer(v, 32, 393, 0x1ebdb80, operation_failure)) {
                    return false;
                }

                return counted(c, v, 40, 48, 136, false, 0x1df6510, operation_failure);
            });
        }
        bool dependencies(Context &c, View v, std::uint32_t kind, diagnostics::Failure &operation_failure) {
            switch (kind) {
            case 133: {
                for (const auto slot : {16, 24}) {
                    if (!counted(
                            c, v, slot, 8, slot == 16 ? 8 : 4, true, 0x1f24640, operation_failure, {}, Width::I32)) {
                        return false;
                    }
                }
                break;
            }
            case 137: {
                if (!counted(c, v, 8, 16, 120, false, 0x1f1cfa0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 166: {
                if (!c.asset_pointer(v, 24, 165, 0x1e74a10, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 32, 12, 1, false, 0x1e750c0, operation_failure)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        40,
                        16,
                        8,
                        false,
                        0x1e750c0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 6, 0x1df0a90, operation_failure);
                },
                        Width::U16)) {
                    return false;
                }

                break;
            }
            case 312: {
                if (!counted(c,
                        v,
                        8,
                        28,
                        56,
                        false,
                        0x1e51900,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto [slot, at, stride] : {std::tuple{0, 44, 2},
                             std::tuple{8, 46, 2},
                             std::tuple{16, 48, 4},
                             std::tuple{24, 48, 4},
                             std::tuple{32, 50, 4}}) {
                        if (!counted(c, row, slot, at, stride, false, 0x1e524e0, operation_failure, {}, Width::U16)) {
                            return false;
                        }
                    }
                    return true;
                },
                        Width::U16)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        16,
                        30,
                        8,
                        false,
                        0x1e51900,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 6, 0x1df0a90, operation_failure);
                },
                        Width::U16)) {
                    return false;
                }

                break;
            }
            case 325: {
                if (!counted(c,
                        v,
                        16,
                        24,
                        80,
                        true,
                        0x1e12d10,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto at : {40, 48, 56, 64}) {
                        if (!c.asset_pointer(row, at, 58, 0x1df1a50, operation_failure)) {
                            return false;
                        }
                    }
                    return true;
                })) {
                    return false;
                }

                break;
            }
            default: {
                break;
            }
            }
            return true;
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{133, 32},
            {137, 24},
            {166, 48},
            {312, 32},
            {325, 32},
            {253, 24},
            {357, 56},
            {215, 424},
            {237, 40},
            {242, 48},
            {266, 128},
            {267, 144},
            {268, 48}};
    } // namespace
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool animation_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(animation::layouts, kind, &animation::Layout::kind) != std::end(animation::layouts);
    }
    bool walk_animation_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto it = std::ranges::find(animation::layouts, c.kind, &animation::Layout::kind);
        if (it == std::end(animation::layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.animation.animation_input_reader_has_not_been_migrated"));
            return false;
        }
        const auto kind = c.kind;
        auto size = it->size;
        if (kind == 357 && c.alternative(WireLayout::hyperpose_features)) {
            size = 64;
        }
        if (kind == 267 && c.alternative(WireLayout::xanim_graph)) {
            size = 136;
        }
        if (kind == 237 && c.alternative(WireLayout::xanim_tree)) {
            size = 48;
        }
        if (kind == 253 && c.alternative(WireLayout::sound_breath_state_root40)) {
            size = 40;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (kind == 266) {
            return animation::water_1f1edd0(c, v, operation_failure);
        }
        if (kind == 267) {
            return animation::water_1f21a20(c, v, operation_failure);
        }
        if (kind == 268) {
            return animation::water_1f1dff0(c, v, operation_failure);
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 133: {
            }
            case 137: {
            }
            case 166: {
            }
            case 312: {
            }
            case 325: {
                if (!animation::dependencies(c, v, kind, operation_failure)) {
                    return false;
                }

                break;
            }
            case 357: {
                if (!animation::batch357(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 253: {
                if (!animation::batch253(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 215: {
                if (!animation::node215(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 237: {
                if (!animation::counted(c, v, 16, 12, 16, false, 0x1f1d550, operation_failure)) {
                    return false;
                }

                if (!animation::counted(c, v, 32, 24, 56, false, 0x1f1d550, operation_failure, animation::tree_row)) {
                    return false;
                }

                if (v.size == 48) {
                    if (!animation::water_array(c,
                            v,
                            animation::Width::U32,
                            40,
                            28,
                            24,
                            false,
                            0x1f98220,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return animation::water_array(c,
                            row,
                            animation::Width::U32,
                            16,
                            8,
                            56,
                            false,
                            0x1f987f0,
                            animation::tree_row,
                            operation_failure);
                    },
                            operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 242: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 16, 16, read_2, operation_failure, 0x1f14c00)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_2, operation_failure)) {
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
