#include <qcodex/localization/message.hpp>
// Literal AI and behavior-tree inputs; no runtime behavior evaluation.
#include "zone.hpp"
#include <format>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        enum class Count {
            signed32,
            unsigned64
        };
        bool ai_array(Context &c,
            View v,
            std::size_t slot,
            std::size_t count_at,
            Count width,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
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
            if (width == Count::signed32) {
                std::int32_t n;
                if (!c.field<std::int32_t>(v, count_at, n, operation_failure, rva)) {
                    return false;
                }
                if (n < 0) {
                    operation_failure = c.failure(rva,
                        count_at,
                        "invalid_input",
                        qcodex::localization::message("message.ai-inputs.negative_signed_ai_array_count"));
                    return false;
                }
                count = static_cast<std::size_t>(n);
            } else {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(v, count_at, read_1, operation_failure, rva)) {
                    return false;
                }
                count = read_1;
            }
            std::size_t read_2;
            if (!c.checked_size(count, stride, read_2, operation_failure, rva, count_at)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_3;
            if (!c.read(read_2, read_3, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_3;
            qcodex::asset_readers::ff25::native::fastfile::zone::View rows;
            if (!c.bind_reference(ref, data, rows, operation_failure)) {
                return false;
            }
            if (recurse && child) {
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                    if (!c.subview(rows, i * stride, stride, read_4, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(c, read_4, operation_failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool script_row(Context &c, View v, diagnostics::Failure &operation_failure) {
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
        bool shape_registration(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return c.with_stream(1, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
                if (!c.read(8, read_1, operation_failure)) {
                    return false;
                }
                const auto [key_view, _] = read_1;
                std::uint64_t key;
                if (!c.field<std::uint64_t>(key_view, 0, key, operation_failure, rva)) {
                    return false;
                }
                if ((key & (std::uint64_t{1} << 61)) == 0 && !c.data.name_pool.contains(key & token_mask)) {
                    c.edit(c.data.name_pool, key & token_mask) = v;
                }
                return true;
            }, operation_failure);
        }
        bool shape_lookup(
            Context &c, View v, std::size_t slot, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.require_state("name_pool", key & token_mask, operation_failure, slot)) {
                return false;
            }

            if (const auto it = c.data.name_pool.find(key & token_mask); it != c.data.name_pool.end()) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
                if (!c.bytes(it->second, read_1, operation_failure)) {
                    return false;
                }
                static_cast<void>(read_1);
                c.edit(c.data.bindings, {v.allocation, v.offset + slot}) = {it->second};
                c.edit(c.data.binding_dependencies, {v.allocation, v.offset + slot}) =
                    std::format("name_pool:0x{:016x}", key & token_mask);
            }

            return true;
        }
        bool sight_row(Context &c, View v, bool expanded, diagnostics::Failure &operation_failure) {
            const bool current_mp = v.size == 168;
            const std::uint32_t rva = current_mp ? 0x1d6d0e0 : expanded ? 0x1f2b980 : 0x1eb82b0;
            const std::uint32_t shape_rva = current_mp ? 0x1c6b660 : expanded ? 0x1e2e760 : 0x1dc6890;
            const std::size_t shape_size = current_mp ? 56 : expanded ? 52 : 48;
            const std::size_t selection_offset = current_mp ? 0x38 : expanded ? 0x34 : 0x30;
            const std::size_t variant_offset = current_mp ? 0x40 : 0x38;
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, shape_size, read_1, operation_failure, shape_rva)) {
                return false;
            }
            if (!shape_registration(c, read_1, shape_rva, operation_failure)) {
                return false;
            }

            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, selection_offset, read_2, operation_failure, rva)) {
                return false;
            }
            switch (read_2) {
            case 1: {
                if (!shape_lookup(c, v, variant_offset, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                const std::uint32_t volume_rva = current_mp ? 0x1c6f4c0 : expanded ? 0x1e325c0 : 0x1dca480;
                qcodex::asset_readers::ff25::native::fastfile::zone::View volume;
                if (!c.subview(v, variant_offset, 104, volume, operation_failure, volume_rva)) {
                    return false;
                }
                if (!shape_lookup(c, volume, 0, volume_rva, operation_failure)) {
                    return false;
                }

                if (!ai_array(c, volume, 0x10, 8, Count::signed32, 28, false, volume_rva, operation_failure)) {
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
        bool sight(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool expanded = v.size == 64;
            bool current_mp = false;
            if (expanded) {
                // 01D6D1C4–01D6D22E 从相同的 64 字节根选择分部更宽的行。
                std::uint64_t rows;
                std::int32_t count;
                if (!c.field<std::uint64_t>(v, 0x28, rows, operation_failure, 0x1d6d0e0) ||
                    !c.field<std::int32_t>(v, 0x30, count, operation_failure, 0x1d6d0e0)) {
                    return false;
                }
                current_mp = rows && count > 0 && c.alternative(WireLayout::sight_shape_row168);
            }
            return ai_array(c,
                v,
                0x28,
                0x30,
                Count::signed32,
                current_mp ? 168 : 160,
                false,
                current_mp ? 0x1d6d0e0 : expanded ? 0x1f2b980 : 0x1eb82b0,
                operation_failure,
                [expanded](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return sight_row(c, row, expanded, operation_failure);
            });
        }
        bool sight_template(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto group : {8, 0xb0, 0x158, 0x200}) {
                for (std::size_t i = 0; i < 21; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, group + i * 8, 93, 0x1eb8050, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        bool chatter_tree(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!ai_array(c, v, 0x10, 0x20, Count::signed32, 16, false, 0x1de8560, operation_failure)) {
                return false;
            }

            return ai_array(c, v, 0x18, 0x2c, Count::signed32, 8, true, 0x1de8560, operation_failure);
        }
        bool chatter_event(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool expanded = v.size == 128;
            const std::uint32_t rva = expanded ? 0x1e509a0 : 0x1de7c50;
            const auto shift = expanded ? 8u : 0u;
            if (!ai_array(c, v, 0x20, 0x38 + shift, Count::signed32, 4, false, rva, operation_failure, script_row)) {
                return false;
            }

            if (!ai_array(c, v, 0x28, 0x38 + shift, Count::signed32, 4, false, rva, operation_failure)) {
                return false;
            }

            if (!ai_array(c, v, 0x30, 0x38 + shift, Count::signed32, 1, false, rva, operation_failure)) {
                return false;
            }

            if (expanded) {
                if (!ai_array(c, v, 0x38, 0x40, Count::signed32, 1, false, rva, operation_failure)) {
                    return false;
                }
            }
            if (!ai_array(c, v, 8, 0x64 + shift, Count::signed32, 8, false, rva, operation_failure)) {
                return false;
            }

            if (!ai_array(c, v, 0x10, 0x68 + shift, Count::signed32, 8, false, rva, operation_failure)) {
                return false;
            }

            return ai_array(c, v, 0x18, 0x6c + shift, Count::signed32, 4, false, rva, operation_failure, script_row);
        }
        using BehaviorChild = bool (*)(Context &, View, std::uint32_t, diagnostics::Failure &);
        bool behavior_array(Context &c,
            View v,
            std::size_t slot,
            std::size_t count_at,
            bool signed_count,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            BehaviorChild child = nullptr) {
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
            if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                return false;
            }
            std::size_t count = 0;
            if (signed_count) {
                std::int32_t n;
                if (!c.field<std::int32_t>(v, count_at, n, operation_failure, rva)) {
                    return false;
                }
                if (n < 0) {
                    operation_failure = c.failure(rva,
                        count_at,
                        "invalid_input",
                        qcodex::localization::message("message.ai-inputs.negative_signed_behavior_array_count"));
                    return false;
                }
                count = static_cast<std::size_t>(n);
            } else {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, count_at, read_1, operation_failure, rva)) {
                    return false;
                }
                count = read_1;
            }
            std::size_t read_2;
            if (!c.checked_size(count, stride, read_2, operation_failure, rva, count_at)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_3;
            if (!c.read(read_2, read_3, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_3;
            qcodex::asset_readers::ff25::native::fastfile::zone::View rows;
            if (!c.bind_reference(ref, data, rows, operation_failure)) {
                return false;
            }
            if (recurse && child) {
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                    if (!c.subview(rows, i * stride, stride, read_4, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(c, read_4, rva, operation_failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool parameter(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 4, read_1, operation_failure, rva)) {
                return false;
            }
            if (read_1 == 2) {
                if (!script_row(c, v, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool node(Context &c, View v, std::uint32_t, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 8, 0x1defd10, operation_failure)) {
                return false;
            }

            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 0x10, read_2, operation_failure, 0x1defd10)) {
                return false;
            }
            if (read_2 == 7) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, 0x18, 32, read_1, operation_failure, 0x1deea60)) {
                    return false;
                }
                if (!behavior_array(c, read_1, 0, 0x14, true, 8, 0x1deea60, operation_failure, parameter)) {
                    return false;
                }
            }

            return true;
        }
        bool tagged(Context &c, View v, std::uint32_t, diagnostics::Failure &operation_failure) {
            std::uint32_t rva = 0;
            std::size_t count_at = 0xc;
            std::uint8_t v_field_0_value;
            if (!c.field<std::uint8_t>(v, 0, v_field_0_value, operation_failure, 0x1def5e0)) {
                return false;
            }
            switch (v_field_0_value) {
            case 0: {
                rva = 0x1def3a0;
                break;
            }
            case 1: {
                rva = 0x1deecc0;
                break;
            }
            case 2: {
                rva = 0x1def160;
                break;
            }
            case 8: {
                rva = 0x1def700;
                count_at = 0x10;
                break;
            }
            default: {
                return true;
            }
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 8, 24, read_2, operation_failure, rva)) {
                return false;
            }
            return behavior_array(c, read_2, 0, count_at, true, 8, rva, operation_failure, parameter);
        }
        bool behavior(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr std::uint32_t rva = 0x1df00e0;
            if (!behavior_array(c, v, 8, 0x28, false, 64, rva, operation_failure, node)) {
                return false;
            }

            if (!behavior_array(c, v, 0x10, 0x2a, false, 4, rva, operation_failure)) {
                return false;
            }

            if (!behavior_array(c, v, 0x18, 0x2a, false, 16, rva, operation_failure)) {
                return false;
            }

            return behavior_array(c, v, 0x20, 0x2c, false, 32, rva, operation_failure, tagged);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
            std::uint32_t rva;
        };
        constexpr Layout layouts[] = {{62, 24, 0x1f26120},
            {93, 56, 0x1eb82b0},
            {94, 680, 0x1eb8800},
            {101, 64, 0x1de8560},
            {102, 120, 0x1de7c50},
            {180, 24, 0x1dc44d0},
            {91, 48, 0x1df00e0}};
    } // namespace
    bool ai_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_ai_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto it = std::ranges::find(layouts, c.kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.ai-inputs.ai_input_reader_has_not_been_migrated"));
            return false;
        }
        const auto size = c.kind == 93 && c.alternative(WireLayout::sight_shape) ? 64
            : c.kind == 102 && c.alternative(WireLayout::chatter_event_buffer)   ? 128
                                                                                 : it->size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (c.kind) {
            case 62: {
                if (!ai_array(c, v, 0x10, 8, Count::unsigned64, 8, false, it->rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 93: {
                if (!sight(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 94: {
                if (!sight_template(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 101: {
                if (!chatter_tree(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 102: {
                if (!chatter_event(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 180: {
                if (!ai_array(c, v, 8, 0x10, Count::signed32, 72, false, it->rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 91: {
                if (!behavior(c, v, operation_failure)) {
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
