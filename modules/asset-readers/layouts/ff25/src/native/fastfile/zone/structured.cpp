#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "auxiliary.hpp"
#include "animation.hpp"
#include "field_arrays.hpp"
#include "tables.hpp"
#include <tuple>
#include <array>
#include <span>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using field_arrays::Count;
        using field_arrays::field_array;

        /// @brief MP 1CF48D0 与 SP 1E38B40 的 40 B 根和三组 u16 计数数组。
        bool physics_bone_graph(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e38b40;
            return field_array(context, root, 8, Count::U16(32), 24, false, reader, failure) &&
                field_array(context, root, 16, Count::U16(34), 2, false, reader, failure) &&
                field_array(context,
                    root,
                    24,
                    Count::U16(38),
                    24,
                    false,
                    reader,
                    failure,
                    [](Context &source, View row, diagnostics::Failure &issue) {
                return field_array(source, row, 0, Count::U16(16), 8, false, 0x1e38dd0, issue);
            });
        }

        /// @brief 两侧确认 16 B 声音别名行读取独立的 u32 identifier 和对应的伴随源字。
        bool ai_sound_alias_ids(Context &context, View row, diagnostics::Failure &failure) {
            return field_array(context, row, 0, Count::I32(8), 4, false, 0x1d62d40, failure, animation::script_remap);
        }

        bool ai_sound_alias_table(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1d62af0;
            if (!field_array(context,
                    root,
                    8,
                    Count::I32(16),
                    24,
                    false,
                    reader,
                    failure,
                    [](Context &source, View row, diagnostics::Failure &issue) {
                return field_array(source, row, 0, Count::I32(16), 16, false, 0x1d88210, issue, ai_sound_alias_ids);
            })) {
                return false;
            }
            View tail;
            return context.subview(root, 24, 16, tail, failure, reader) && ai_sound_alias_ids(context, tail, failure);
        }

        /// @brief 24 B AI 例程的 32 B、40 B 子表仅通过已确认的 type 273 槽继续。
        bool ai_routine(Context &context, View root, diagnostics::Failure &failure) {
            return field_array(context,
                root,
                8,
                Count::U32(16),
                32,
                true,
                0x1d74850,
                failure,
                [](Context &source, View row, diagnostics::Failure &issue) {
                return field_array(source,
                    row,
                    16,
                    Count::U32(24),
                    40,
                    true,
                    0x1d74850,
                    issue,
                    [](Context &source, View child, diagnostics::Failure &issue) {
                    return source.asset_pointer(child, 32, 273, 0x1d6ec80, issue);
                });
            });
        }

        /// @brief 按两侧的选择字节读伴随 namespace；源槽保留原 u32。
        bool ai_action_settings(Context &context, View root, diagnostics::Failure &failure) {
            std::uint8_t selector;
            if (!context.field<std::uint8_t>(root, 24, selector, failure, 0x1d6ec80)) {
                return false;
            }
            context.describe_field(root, 24, "selector");
            switch (selector) {
            case 1:
                return animation::remap_at(context, root, 12, failure) &&
                    animation::remap_at(context, root, 16, failure);
            case 3:
                return animation::remap_at(context, root, 8, failure) &&
                    animation::remap_at(context, root, 12, failure);
            default:
                return true;
            }
        }

        /// @brief MP 和 SP 各自确认的遥测资产载荷顺序。分配对齐不改变 BODY 读取位置。
        bool radiant_telemetry(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1cfd450;
            constexpr std::array<std::array<std::size_t, 4>, 8> arrays{{{{0x10, 0x08, 12, 4}},
                {{0x20, 0x18, 16, 4}},
                {{0x28, 0x18, 20, 4}},
                {{0x38, 0x30, 4, 4}},
                {{0x48, 0x40, 8, 4}},
                {{0x58, 0x50, 20, 4}},
                {{0x68, 0x60, 20, 4}},
                {{0x78, 0x70, 1, 1}}}};
            for (const auto &[slot, count, stride, alignment] : arrays) {
                if (!field_array(
                        context, root, slot, Count::U32(count), stride, true, reader, failure, {}, alignment)) {
                    return false;
                }
            }
            for (const std::size_t offset : {0x80, 0x98}) {
                const auto helper = offset == 0x80 ? 0x1cfda10u : 0x1cfdba0u;
                View block;
                if (!context.subview(root, offset, 24, block, failure, helper)) {
                    return false;
                }
                context.observe_embedded(root, block, offset == 0x80 ? "block_80" : "block_98");
                if (!field_array(context, block, 0, Count::U32(16), 1, true, helper, failure, {}, 64) ||
                    !field_array(context, block, 8, Count::U16(20), 4, true, helper, failure, {}, 4)) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 两侧 64 B 行中的五个原始 CString 槽按读取顺序处理。
        bool build_digest(Context &context, View root, diagnostics::Failure &failure) {
            return field_array(context,
                root,
                16,
                Count::U64(8),
                64,
                false,
                0x1d98160,
                failure,
                [](Context &source, View row, diagnostics::Failure &issue) {
                for (const std::size_t slot : {0x00, 0x18, 0x20, 0x28, 0x30}) {
                    if (!string_field(source, row, slot, 0x1d98400, issue)) {
                        return false;
                    }
                }
                return true;
            },
                8);
        }

        /// @brief 原 24 B 和 40 B 记录按各自 selector 决定 CString 分支。
        bool visual_script_text(Context &context,
            View row,
            std::size_t selector_at,
            std::size_t slot,
            std::uint32_t reader,
            diagnostics::Failure &failure) {
            std::int32_t selector;
            if (!context.field<std::int32_t>(row, selector_at, selector, failure, reader)) {
                return false;
            }
            return selector != 3 || string_field(context, row, slot, reader, failure);
        }

        bool visual_script_row(Context &context, View row, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1ea4620;
            return field_array(context,
                       row,
                       40,
                       Count::I32(64),
                       24,
                       true,
                       reader,
                       failure,
                       [](Context &source, View child, diagnostics::Failure &issue) {
                return field_array(source,
                    child,
                    16,
                    Count::Fixed(1),
                    24,
                    true,
                    0x1ea4520,
                    issue,
                    [](Context &source, View text, diagnostics::Failure &issue) {
                    return visual_script_text(source, text, 0, 8, 0x1ea3bc0, issue);
                },
                    8);
            },
                       8) &&
                field_array(context, row, 48, Count::I32(68), 16, true, reader, failure, {}, 8) &&
                field_array(context,
                    row,
                    56,
                    Count::I32(72),
                    40,
                    true,
                    reader,
                    failure,
                    [](Context &source, View text, diagnostics::Failure &issue) {
                return visual_script_text(source, text, 16, 24, 0x1ea48d0, issue);
            },
                    8);
        }

        bool visual_script(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1ea40d0;
            return field_array(context, root, 8, Count::I32(16), 80, true, reader, failure, visual_script_row, 8) &&
                field_array(context, root, 24, Count::I32(32), 16, true, reader, failure, {}, 4);
        }

        /// @brief MP 405 的 40 B 路径含 +8 内嵌 16 B 描述与 24 B 行。
        bool fire_reactive_package(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1c4c6a0;
            View descriptor;
            if (!context.subview(root, 8, 16, descriptor, failure, reader)) {
                return false;
            }
            context.observe_embedded(root, descriptor, "descriptor_08");
            return field_array(context,
                descriptor,
                0,
                Count::U8(8),
                24,
                true,
                reader,
                failure,
                [](Context &source, View row, diagnostics::Failure &issue) {
                // MP 样本首行 +0x00 使用已载入别名，+0x10 使用单独的内联字节。
                return field_array(source, row, 0, Count::U8(8), 8, true, reader, issue, {}, 4) &&
                    field_array(source, row, 16, Count::U32(12), 1, false, reader, issue, {}, 1);
            },
                8);
        }

        // feature_inputs.rs checks size only after begin and an optional inline gate.
        bool data_reference(Context &c,
            View v,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, count, stride, gate, rva, child, false, validation, operation_failure);
        }
        bool data_array(Context &, View, diagnostics::Failure &operation_failure);
        bool data_object(Context &, View, diagnostics::Failure &operation_failure);
        bool data_string(Context &c, View v, diagnostics::Failure &operation_failure) {
            return string_field(c, v, 0, 0x1ea2130, operation_failure);
        }
        bool data_string_wrapper(Context &c, View v, diagnostics::Failure &operation_failure) {
            return data_reference(c, v, 0, 1, 16, true, 0x1ea2030, operation_failure, data_string);
        }
        bool data_string_24(Context &c, View v, diagnostics::Failure &operation_failure) {
            return data_reference(c, v, 0, 1, 16, true, 0x1ea2320, operation_failure, data_string);
        }
        bool data_union(Context &ctx,
            View object,
            std::size_t slot,
            View tag_object,
            std::size_t tag_slot,
            diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ea3500, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t tag;
                if (!c.field<std::uint8_t>(tag_object, tag_slot, tag, operation_failure, 0x1ea3500)) {
                    return false;
                }
                std::size_t size = 0;
                bool gate = true;
                Child child;
                switch (tag) {
                case 5: {
                    size = 16;
                    child = data_string;
                    break;
                }
                case 6: {
                }
                case 7: {
                    size = 32;
                    child = data_array;
                    break;
                }
                case 8: {
                    size = 32;
                    child = data_object;
                    break;
                }
                case 9: {
                }
                case 18: {
                    size = 24;
                    gate = false;
                    child = data_string_24;
                    break;
                }
                case 10: {
                    size = 16;
                    child = data_string_wrapper;
                    break;
                }
                default: {
                    return true;
                }
                }
                return data_reference(c, object, slot, 1, size, gate, 0x1ea3500, operation_failure, child);
            }, operation_failure);
        }
        bool data_value(Context &c, View v, diagnostics::Failure &operation_failure) {
            return data_union(c, v, 8, v, 0, operation_failure);
        }
        bool data_array(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ea2a60, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(object, 0x18, count, operation_failure, 0x1ea2a60)) {
                    return false;
                }
                for (const auto slot : {0, 8}) {
                    if (!data_reference(c, object, slot, count, 8, true, 0x1ea2a60, operation_failure)) {
                        return false;
                    }
                }
                return data_reference(c, object, 0x10, count, 16, true, 0x1ea2a60, operation_failure, data_value);
            }, operation_failure);
        }
        bool data_array_pointer(Context &c, View v, diagnostics::Failure &operation_failure) {
            return data_reference(c, v, 0, 1, 32, true, 0x1ea3190, operation_failure, data_array);
        }
        bool data_entry(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t count;
            if (!c.field<std::uint32_t>(v, 0x1c, count, operation_failure, 0x1ea2520)) {
                return false;
            }
            if (!data_reference(c, v, 8, count, 16, true, 0x1ea2520, operation_failure, data_value)) {
                return false;
            }

            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 0x20, read_1, operation_failure, 0x1ea2520)) {
                return false;
            }
            count = read_1;
            if (!data_reference(c, v, 0x10, count, 8, true, 0x1ea2520, operation_failure)) {
                return false;
            }

            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 0x18, read_2, operation_failure, 0x1ea2520)) {
                return false;
            }
            count = read_2;
            if (!data_reference(c, v, 0, count, 4, true, 0x1ea2520, operation_failure)) {
                return false;
            }

            return data_union(c, v, 0x30, v, 0x28, operation_failure);
        }
        bool data_entry_array(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 0x10, read_1, operation_failure, 0x1ea28d0)) {
                return false;
            }
            return data_reference(c, v, 8, read_1, 56, true, 0x1ea28d0, operation_failure, data_entry);
        }
        bool data_object(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ea3190, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(object, 0x18, count, operation_failure, 0x1ea3190)) {
                    return false;
                }
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(object, 0, read_1, operation_failure, 0x1ea3190)) {
                    return false;
                }
                const auto child = read_1 == 6 ? Child{data_array_pointer} : Child{};
                if (!data_reference(c, object, 8, count, 8, true, 0x1ea3190, operation_failure, child)) {
                    return false;
                }

                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(object, 0x1c, read_2, operation_failure, 0x1ea3190)) {
                    return false;
                }
                return data_reference(
                    c, object, 0x10, read_2, 24, true, 0x1ea3190, operation_failure, data_entry_array);
            }, operation_failure);
        }

        /// @brief 两侧编辑器部件分别复用本侧证实的预载 32 B object 语法。
        bool map_editor_part(Context &context, View root, bool list, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e07d00;
            if (list) {
                if (!field_array(context,
                        root,
                        16,
                        Count::U32(8),
                        8,
                        false,
                        0x1e081e0,
                        failure,
                        [](Context &source, View row, diagnostics::Failure &issue) {
                    return source.asset_pointer(row, 0, map_editor_part_kind, 0x1e07a90, issue);
                },
                        8)) {
                    return false;
                }
            } else if (!string_field(context, root, 24, reader, failure) ||
                !string_field(context, root, 32, reader, failure)) {
                return false;
            }
            View object;
            if (!context.subview(root, list ? 24 : 48, 32, object, failure, reader)) {
                return false;
            }
            context.observe_embedded(root, object, list ? "object_18" : "object_30");
            return data_array(context, object, failure);
        }
        bool sound_1ebb180(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 8, read_1, operation_failure, 0x1ebb180)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(c,
                v,
                0,
                read_1,
                8,
                true,
                0x1ebb180,
                operation_checked_value,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 156, 0x1ec64e0, operation_failure);
            });
        }
        bool sound_1eba280(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr std::pair<std::uint32_t, std::uint32_t> slots[] = {
                {202, 0x1eba3d0}, {207, 0x1eba630}, {236, 0x1eba900}, {233, 0x1ebabe0}, {328, 0x1ebaeb0}};
            for (std::size_t n = 0; n < std::size(slots); ++n) {
                if (!c.asset_pointer(v, n * 8, slots[n].first, slots[n].second, operation_failure)) {
                    return false;
                }
            }
            std::size_t modifier_offset = 0x30;
            if (v.size == 280) {
                if (!c.asset_pointer(v, 0x28, 398, 0x1f2eb00, operation_failure)) {
                    return false;
                }

                std::uint64_t envelope_slot, compact_modifier_slot, expanded_modifier_slot;
                if (!c.field<std::uint64_t>(v, 0x30, envelope_slot, operation_failure, 0x1d6f2a0) ||
                    !c.field<std::uint64_t>(v, 0x38, compact_modifier_slot, operation_failure, 0x1eba280) ||
                    !c.field<std::uint64_t>(v, 0x40, expanded_modifier_slot, operation_failure, 0x1d6f2a0)) {
                    return false;
                }
                if (!envelope_slot && !compact_modifier_slot && !expanded_modifier_slot) {
                    return true;
                }

                // 旧 MP 0x1f2dc1b / SP 0x1f0311b 从 +0x38 读取修饰器引用。
                // 现装 MP 也会在两个旧槽均为空时从 +0x40 复用已登记的 16 字节修饰器项。
                // 名称池分支只用原生低 60 位索引，串行标志位 61/62 不改变池键。
                constexpr auto serialized_payload = (1ull << 63) | (1ull << 60);
                const auto compact_modifier_key = compact_modifier_slot & token_mask;
                const auto expanded_modifier_key = expanded_modifier_slot & token_mask;
                std::uint64_t evidence_key = 0;
                std::size_t evidence_offset = 0;
                if (compact_modifier_key && !(compact_modifier_slot & serialized_payload) &&
                    !c.data.name_pool.contains(compact_modifier_key)) {
                    evidence_key = compact_modifier_key;
                    evidence_offset = 0x38;
                } else if (!envelope_slot && !compact_modifier_slot && expanded_modifier_key &&
                    !(expanded_modifier_slot & serialized_payload)) {
                    const auto modifier = c.data.name_pool.find(expanded_modifier_key);
                    if (modifier != c.data.name_pool.end() && modifier->second.size == 16) {
                        evidence_key = expanded_modifier_key;
                        evidence_offset = 0x40;
                    }
                }
                bool current_layout_verified = false;
                if (evidence_key) {
                    diagnostics::Failure visibility_failure;
                    current_layout_verified =
                        c.require_state("name_pool", evidence_key, visibility_failure, evidence_offset);
                    if (!current_layout_verified && visibility_failure.code != "dependency_unresolved") {
                        operation_failure = std::move(visibility_failure);
                        return false;
                    }
                }

                // 0x1d6f2a0 / 0x2104af0 在 +0x30 接入包络，并于 +0x40 读取修饰器。
                const bool has_envelope =
                    current_layout_verified || c.alternative(WireLayout::soundbank_envelope_properties);
                if (has_envelope && !c.asset_pointer(v, 0x30, sound_hdr_envelope_kind, 0x1d70260, operation_failure)) {
                    return false;
                }
                modifier_offset = has_envelope ? 0x40 : 0x38;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(c,
                v,
                modifier_offset,
                1,
                16,
                true,
                0x1eba280,
                operation_checked_value,
                operation_failure,
                sound_1ebb180);
        }
        bool sound_properties_reference(Context &c, View parent, diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(parent, 8, key, operation_failure, 0x1f2f8f0)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(parent, 8, 0x1f2f8f0, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, true, ref, operation_failure, true, ReferenceEffects::nested)) {
                return false;
            }
            if (!ref.inline_data) {
                return true;
            }
            const std::size_t size = c.alternative(WireLayout::soundbank_properties) ? 280 : 288;
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(size, read_1, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_1;
            qcodex::asset_readers::ff25::native::fastfile::zone::View object;
            if (!c.bind_reference(ref, data, object, operation_failure)) {
                return false;
            }
            if (recurse) {
                if (!sound_1eba280(c, object, operation_failure)) {
                    return false;
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool sound_1ebbba0(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!sound_properties_reference(c, v, operation_failure)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            if (!array(c, v, 0x10, 1, 32, true, 0x1ebbba0, operation_checked_value, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 0x20, 186, 0x1ebbd40, operation_failure);
        }
        bool sound_1dffaa0(Context &c, View v, diagnostics::Failure &operation_failure) {
            // Both counts are read before either child, even when its pointer is null.
            std::uint16_t a;
            if (!c.field<std::uint16_t>(v, 0x34, a, operation_failure, 0x1dffaa0)) {
                return false;
            }
            std::uint8_t b;
            if (!c.field<std::uint8_t>(v, 0x41, b, operation_failure, 0x1dffaa0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 0x10, a, 48, false, 0x1dffaa0, validated_view, operation_failure, sound_1ebbba0)) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 0x20, b, 12, false, 0x1dffaa0, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool soundbank(Context &c, View v, bool counted_null_branch, diagnostics::Failure &operation_failure) {
            const auto count_field = v.size == 72 ? 0x38u : 0x34u;
            if (counted_null_branch) {
                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(v, 0x20, read_2, operation_failure, 0x1ebd610)) {
                    return false;
                }
                if (read_2) {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(v, count_field, read_1, operation_failure, 0x1ebd610)) {
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
                    if (!array(
                            c, v, 0x20, read_1, 72, false, 0x1ebd610, validation, operation_failure, sound_1dffaa0)) {
                        return false;
                    }
                }

                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, 0x28, read_4, operation_failure, 0x1ebd610)) {
                    return false;
                }
                if (read_4) {
                    std::uint32_t read_3;
                    if (!c.field<std::uint32_t>(v, count_field, read_3, operation_failure, 0x1ebd610)) {
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
                    if (!array(c, v, 0x28, read_3, 4, true, 0x1ebd610, validation, operation_failure)) {
                        return false;
                    }
                }

            } else {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, count_field, count, operation_failure, 0x1ebd610)) {
                    return false;
                }
                if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                    !array(c, v, 0x20, count, 72, false, 0x1ebd610, validated_view, operation_failure, sound_1dffaa0)) {
                    return false;
                }
                if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                    !array(c, v, 0x28, count, 4, true, 0x1ebd610, validated_view, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool modifier_parameters(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t v_field_0_value;
            if (!c.field<std::uint64_t>(v, 0, v_field_0_value, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!v_field_0_value) {
                return true;
            }

            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 8, read_2, operation_failure, 0x1df25e0)) {
                return false;
            }
            return data_reference(c,
                v,
                0,
                read_2,
                24,
                true,
                0x1df25e0,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t row_field_0_value;
                if (!c.field<std::uint64_t>(row, 0, row_field_0_value, operation_failure, 0x1e4a840)) {
                    return false;
                }
                if (row_field_0_value) {
                    std::uint8_t read_1;
                    if (!c.field<std::uint8_t>(row, 8, read_1, operation_failure, 0x1e4a840)) {
                        return false;
                    }
                    if (!data_reference(c, row, 0, read_1, 8, true, 0x1e4a840, operation_failure)) {
                        return false;
                    }
                }

                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(row, 16, read_4, operation_failure, 0x1e4a840)) {
                    return false;
                }
                if (read_4) {
                    std::uint32_t read_3;
                    if (!c.field<std::uint32_t>(row, 12, read_3, operation_failure, 0x1e4a840)) {
                        return false;
                    }
                    if (!data_reference(c, row, 16, read_3, 1, true, 0x1e4a840, operation_failure)) {
                        return false;
                    }
                }

                return true;
            });
        }
        bool modifier_group(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 0, read_2, operation_failure, 0x1ec5ba0)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1ec5ba0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        0,
                        read_1,
                        8,
                        false,
                        0x1ec5ba0,
                        operation_failure,
                        [](Context &c, View slot, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(slot, 0, 156, 0x1ec64e0, operation_failure);
                })) {
                    return false;
                }
            }

            for (std::size_t slot = 16; slot < v.size; slot += 16) {
                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, slot, read_4, operation_failure, 0x1ec5ba0)) {
                    return false;
                }
                if (read_4) {
                    std::uint32_t read_3;
                    if (!c.field<std::uint32_t>(v, slot + 8, read_3, operation_failure, 0x1ec5ba0)) {
                        return false;
                    }
                    if (!data_reference(c, v, slot, read_3, 4, false, 0x1ec5ba0, operation_failure)) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool modifier(Context &c, View v, diagnostics::Failure &operation_failure) {
            // 当前 MP 两个加载入口 0x1d7c580、0x210df40 均读取 0xd8 字节根和七组参数。
            const bool expanded_root = v.size == 216;
            const std::size_t end_parameters = expanded_root ? 0x90 : 0x80;
            for (std::size_t slot = 0x20; slot < end_parameters; slot += 0x10) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, slot, 16, read_1, operation_failure, 0x1ec6740)) {
                    return false;
                }
                if (!modifier_parameters(c, read_1, operation_failure)) {
                    return false;
                }
            }
            const std::size_t table_offset = end_parameters + 8;
            std::uint64_t table_pointer;
            if (!c.field<std::uint64_t>(v, table_offset, table_pointer, operation_failure, 0x1ec6740)) {
                return false;
            }
            if (table_pointer) {
                std::int32_t table_count;
                if (!c.field<std::int32_t>(v, end_parameters, table_count, operation_failure, 0x1ec6740)) {
                    return false;
                }
                const auto count = static_cast<std::size_t>(static_cast<std::int64_t>(table_count));
                if (!data_reference(c, v, table_offset, count, 40, false, 0x1ec6740, operation_failure)) {
                    return false;
                }
            }

            const std::size_t group_offset = expanded_root ? 0xc8 : 0xb8;
            std::uint64_t group_pointer;
            if (!c.field<std::uint64_t>(v, group_offset, group_pointer, operation_failure, 0x1ec6740)) {
                return false;
            }
            if (group_pointer) {
                // 新版分组由原生读取入口 0x1d7b970、0x210d550 固定为 0x100 字节。
                const std::size_t group_size =
                    expanded_root ? 256 : (c.alternative(WireLayout::modifier_tables) ? 224 : 208);
                if (!data_reference(
                        c, v, group_offset, 1, group_size, false, 0x1ec6740, operation_failure, modifier_group)) {
                    return false;
                }
            }

            return data_reference(c,
                v,
                group_offset + 8,
                1,
                24,
                false,
                0x1ec6740,
                operation_failure,
                [expanded_root](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(row, 16, read_1, operation_failure, 0x1ec6ef0)) {
                    return false;
                }
                if (!read_1) {
                    return true;
                }

                if (expanded_root) {
                    std::uint8_t count;
                    if (!c.field<std::uint8_t>(row, 0xf, count, operation_failure, 0x1d7cdd0)) {
                        return false;
                    }
                    return data_reference(c, row, 16, count, 24, false, 0x1d7cdd0, operation_failure);
                }

                std::uint8_t read_2;
                if (!c.field<std::uint8_t>(row, 12, read_2, operation_failure, 0x1ec6ef0)) {
                    return false;
                }
                std::uint8_t read_3;
                if (!c.field<std::uint8_t>(row, 13, read_3, operation_failure, 0x1f3b300)) {
                    return false;
                }
                const auto compact = read_2, expanded = read_3;
                const auto count = compact == expanded           ? compact
                    : c.alternative(WireLayout::modifier_tables) ? expanded
                                                                 : compact;
                return data_reference(c, row, 16, count, 24, false, 0x1ec6ef0, operation_failure);
            });
        }
        bool sound_tag_entry(Context &context, View object, diagnostics::Failure &operation_failure) {
            return context.with_recursion(0x1f3fb20, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(c, object, 0, 0x1f3fb20, operation_failure)) {
                    return false;
                }

                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(object, 8, read_2, operation_failure, 0x1f3fb20)) {
                    return false;
                }
                if (read_2) {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(object, 16, read_1, operation_failure, 0x1f3fb20)) {
                        return false;
                    }
                    if (!data_reference(
                            c, object, 8, read_1, 24, false, 0x1f3fb20, operation_failure, sound_tag_entry)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool sound_tag_registry(Context &c, View v, diagnostics::Failure &operation_failure) {
            // The compact empty representation contains only the identity and a null
            // descriptor prefix. A populated descriptor needs its own proven layout;
            // do not reinterpret following scalar bytes as the 40-byte form's fields.
            if (v.size == 16) {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(v, 8, read_1, operation_failure, 0x1f3f800)) {
                    return false;
                }
                if (read_1) {
                    operation_failure = c.failure(0x1f3f800,
                        8,
                        "semantic_unknown",
                        qcodex::localization::message(
                            "message.structured.compact_sound_tag_registry_descriptor_is_not_supported"));
                    return false;
                }

                return true;
            }
            std::uint64_t read_3;
            if (!c.field<std::uint64_t>(v, 8, read_3, operation_failure, 0x1f3f800)) {
                return false;
            }
            if (read_3) {
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 16, read_2, operation_failure, 0x1f3f800)) {
                    return false;
                }
                if (!data_reference(c, v, 8, read_2, 24, false, 0x1f3f800, operation_failure, sound_tag_entry)) {
                    return false;
                }
            }

            std::uint64_t read_5;
            if (!c.field<std::uint64_t>(v, 24, read_5, operation_failure, 0x1f3f800)) {
                return false;
            }
            if (read_5) {
                std::uint32_t read_4;
                if (!c.field<std::uint32_t>(v, 32, read_4, operation_failure, 0x1f3f800)) {
                    return false;
                }
                if (!data_reference(c, v, 24, read_4, 4, false, 0x1f3f800, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool sound_tag_parameter_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1f3e840)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1f3e840)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        8,
                        read_1,
                        32,
                        false,
                        0x1f3e840,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    // A 32-byte row contains the existing 16-byte parameter descriptor.
                    // Its gated 24-byte values retain their own two raw-array references.
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(row, 0, 16, read_1, operation_failure, 0x1e5bc20)) {
                        return false;
                    }
                    return modifier_parameters(c, read_1, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
        bool sound_tag_package_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1f3e9f0)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1f3e9f0)) {
                    return false;
                }
                if (!data_reference(
                        c, v, 8, read_1, 48, false, 0x1f3e9f0, operation_failure, sound_tag_parameter_rows)) {
                    return false;
                }
            }

            return true;
        }
        bool sound_tag_package(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1f3f350)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1f3f350)) {
                    return false;
                }
                if (!data_reference(c, v, 8, read_1, 24, false, 0x1f3f350, operation_failure, sound_tag_package_rows)) {
                    return false;
                }
            }

            return true;
        }
        bool sound_tag_manager(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (v.size == 16) {
                return true;
            }
            if (!c.asset_pointer(v, 8, sound_tag_package_kind, 0x1f3f010, operation_failure)) {
                return false;
            }

            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 16, read_2, operation_failure, 0x1f3ee20)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 24, read_1, operation_failure, 0x1f3ee20)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        16,
                        read_1,
                        24,
                        false,
                        0x1f3ee20,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 8, sound_tag_package_kind, 0x1f3f010, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
        bool threat_type(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool alternate = v.size == 80;
            const auto rva = alternate ? 0x1f59570u : v.size == 72 ? 0x1e90530u : 0x1ee20c0u;
            if (alternate) {
                if (!c.asset_pointer(v, 16, 136, 0x1e411b0, operation_failure)) {
                    return false;
                }
            }
            /// @note 72B 原生根把两组 aux0 数组槽移后 8B，不含 80B 根的额外资产引用。
            const std::size_t shift = v.size - 64;
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 40 + shift, read_2, operation_failure, rva)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 36 + shift, read_1, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c, v, 40 + shift, read_1, 20, false, rva, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(v, 56 + shift, read_4, operation_failure, rva)) {
                return false;
            }
            if (read_4) {
                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(v, 48 + shift, read_3, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c, v, 56 + shift, read_3, 2, false, rva, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool reactive_operator(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1f0d970u;
            for (const auto [slot, count_at] : {std::pair{8, 48}, std::pair{16, 52}}) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c, v, slot, read_1, 8, false, rva, operation_failure)) {
                    return false;
                }
            }
            for (const auto [slot, count_at] : {std::pair{24, 56}, std::pair{32, 60}}) {
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, count_at, read_2, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        slot,
                        read_2,
                        8,
                        false,
                        rva,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 226, 0x1f0c120, operation_failure);
                })) {
                    return false;
                }
            }
            return c.asset_pointer(v, 40, 90, 0x1e8c2c0, operation_failure);
        }
        bool generic_blueprint(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1e94d30u;
            if (!string_field(c, v, 16, rva, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 24, 231, 0x1e94ac0, operation_failure)) {
                return false;
            }

            for (const auto [slot, count_at, kind, loader] : {std::tuple{40, 36, 8u, 0x1e47990u},
                     std::tuple{56, 48, 114u, 0x1f164e0u},
                     std::tuple{72, 64, 58u, 0x1e5afe0u}}) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        slot,
                        read_1,
                        16,
                        true,
                        rva,
                        operation_failure,
                        [=](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 8, kind, loader, operation_failure);
                })) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 88, 32, read_2, operation_failure, 0x1f15040)) {
                return false;
            }
            return data_array(c, read_2, operation_failure);
        }
        bool buoyancy_effect(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 8, 0x1f70d70, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 16, 58, 0x1e5afe0, operation_failure);
        }
        bool water_buoyancy(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1f6f8f0u;
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 0x520, read_1, operation_failure, rva)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    8,
                    read_1,
                    16,
                    true,
                    rva,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(row, 4, read_1, operation_failure, 0x1f71b80)) {
                    return false;
                }
                return data_reference(c, row, 8, read_1, 32, true, 0x1f71b80, operation_failure, buoyancy_effect);
            })) {
                return false;
            }

            for (const auto [slot, count_at] : {std::pair{16, 0x524}, std::pair{24, 0x528}}) {
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, count_at, read_2, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c, v, slot, read_2, 32, true, rva, operation_failure, buoyancy_effect)) {
                    return false;
                }
            }

            return true;
        }
        bool table_row(Context &c, View row, diagnostics::Failure &operation_failure) {
            for (const auto at : {8, 16, 24}) {
                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(row, at, read_2, operation_failure, 0x1edae90)) {
                    return false;
                }
                if (read_2) {
                    std::uint16_t read_1;
                    if (!c.field<std::uint16_t>(row, 4, read_1, operation_failure, 0x1edae90)) {
                        return false;
                    }
                    if (!data_reference(c, row, at, read_1, 2, true, 0x1edae90, operation_failure)) {
                        return false;
                    }
                }
            }
            std::uint8_t tag;
            if (!c.field<std::uint8_t>(row, 0, tag, operation_failure, 0x1edb110)) {
                return false;
            }
            std::uint64_t row_field_32_value;
            if (!c.field<std::uint64_t>(row, 32, row_field_32_value, operation_failure, 0x1edb110)) {
                return false;
            }
            if (!row_field_32_value) {
                return true;
            }

            std::uint16_t count;
            if (!c.field<std::uint16_t>(row, 2, count, operation_failure, 0x1edb110)) {
                return false;
            }
            std::size_t stride = 8;
            Child child;
            switch (tag) {
            case 2: {
            }
            case 5: {
            }
            case 6: {
            }
            case 7: {
            }
            case 8: {
            }
            case 10: {
            }
            case 11: {
                break;
            }
            case 3: {
            }
            case 9: {
                stride = 4;
                break;
            }
            case 4: {
                stride = 1;
                break;
            }
            default: {
                child = [](Context &c, View value, diagnostics::Failure &operation_failure) -> bool {
                    return string_field(c, value, 0, 0x1e07a10, operation_failure);
                };
            }
            }
            return data_reference(c, row, 32, count, stride, true, 0x1edb110, operation_failure, child);
        }
        bool string_table(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at, stride] : {std::tuple{24, 8, 40}, std::tuple{32, 16, 8}}) {
                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(v, slot, read_2, operation_failure, 0x1edb5d0)) {
                    return false;
                }
                if (read_2) {
                    std::int32_t read_1;
                    if (!c.field<std::int32_t>(v, count_at, read_1, operation_failure, 0x1edb5d0)) {
                        return false;
                    }
                    const auto count = static_cast<std::size_t>(static_cast<std::int64_t>(read_1));
                    if (!data_reference(c,
                            v,
                            slot,
                            count,
                            stride,
                            true,
                            0x1edb5d0,
                            operation_failure,
                            slot == 24 ? Child{table_row} : Child{})) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool script_union(Context &c, View row, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            std::uint8_t read_7;
            if (!c.field<std::uint8_t>(row, 17, read_7, operation_failure, rva)) {
                return false;
            }
            switch (read_7) {
            case 2: {
            }
            case 4: {
                std::uint8_t read_4;
                if (!c.field<std::uint8_t>(row, 17, read_4, operation_failure, rva)) {
                    return false;
                }
                const auto body = read_4 == 2 ? 0x1e5e310u : 0x1e5e410u;

                std::uint64_t row_data_token;
                if (!c.field<std::uint64_t>(row, 0, row_data_token, operation_failure, body)) {
                    return false;
                }
                if (row_data_token) {
                    std::int32_t read_5;
                    if (!c.field<std::int32_t>(row, 8, read_5, operation_failure, body)) {
                        return false;
                    }
                    if (!data_reference(c,
                            row,
                            0,
                            static_cast<std::size_t>(static_cast<std::int64_t>(read_5)),
                            body == 0x1e5e310 ? 8 : 4,
                            true,
                            body,
                            operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 3: {
                if (!string_field(c, row, 0, 0x1dc1c30, operation_failure)) {
                    return false;
                }

                break;
            }
            case 5: {
                if (!c.asset_pointer(row, 0, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                break;
            }
            case 6: {
                if (!c.asset_pointer(row, 0, 55, 0x1e5dcb0, operation_failure)) {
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
        bool lua_file(Context &c, View v, std::uint32_t kind, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 16, read_2, operation_failure, 0x1e5f1e0)) {
                return false;
            }
            if (read_2) {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(v, 8, read_1, operation_failure, 0x1e5f1e0)) {
                    return false;
                }
                // 两侧的 kind 72 原 reader 对 u64 执行 SHL 3，再提交 byte extent。
                const auto count = kind == 72 ? read_1 & (UINT64_MAX >> 3) : read_1;
                if (!data_reference(c, v, 16, count, 8, false, 0x1e5f1e0, operation_failure)) {
                    return false;
                }
                c.describe_field(v, 16, {}, kind == 72 ? "u64(+0x08) × 8 modulo 2^64" : "u64(+0x08) × 8");
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View images;
            if (!c.subview(v, 32, 16, images, operation_failure, 0x1e5f1e0)) {
                return false;
            }
            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(images, 8, read_4, operation_failure, 0x1ddbe40)) {
                return false;
            }
            if (read_4) {
                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(images, 0, read_3, operation_failure, 0x1ddbe40)) {
                    return false;
                }
                if (!data_reference(c,
                        images,
                        8,
                        read_3,
                        8,
                        true,
                        0x1ddbe40,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 14, 0x1dc1680, operation_failure);
                })) {
                    return false;
                }
            }

            std::uint64_t read_6;
            if (!c.field<std::uint64_t>(v, 48, read_6, operation_failure, 0x1e5f1e0)) {
                return false;
            }
            if (read_6) {
                std::uint16_t read_5;
                if (!c.field<std::uint16_t>(v, 56, read_5, operation_failure, 0x1e5f1e0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        48,
                        read_5,
                        8,
                        true,
                        0x1e5f1e0,
                        operation_failure,
                        [kind](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, kind, 0x1e5ef80, operation_failure);
                })) {
                    return false;
                }
            }

            std::uint64_t read_8;
            if (!c.field<std::uint64_t>(v, 64, read_8, operation_failure, 0x1e5f1e0)) {
                return false;
            }
            if (read_8) {
                std::int32_t read_7;
                if (!c.field<std::int32_t>(v, 60, read_7, operation_failure, 0x1e5f1e0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        64,
                        static_cast<std::size_t>(static_cast<std::int64_t>(read_7)),
                        1,
                        false,
                        0x1e5f1e0,
                        operation_failure)) {
                    return false;
                }
            }

            for (const auto [slot, count_at, rva] : {std::tuple{80, 72, 0x1e5e1c0u}, std::tuple{88, 76, 0x1e5f640u}}) {
                std::uint64_t read_10;
                if (!c.field<std::uint64_t>(v, slot, read_10, operation_failure, 0x1e5f1e0)) {
                    return false;
                }
                if (read_10) {
                    std::uint32_t read_9;
                    if (!c.field<std::uint32_t>(v, count_at, read_9, operation_failure, 0x1e5f1e0)) {
                        return false;
                    }
                    if (!data_reference(c,
                            v,
                            slot,
                            read_9,
                            32,
                            true,
                            0x1e5f1e0,
                            operation_failure,
                            [rva](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return script_union(c, row, rva, operation_failure);
                    })) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool material_tint_animation(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1e6dac0)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1e6dac0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        8,
                        read_1,
                        16,
                        true,
                        0x1e6dac0,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(row, 8, read_2, operation_failure, 0x1e6dc50)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint32_t read_1;
                        if (!c.field<std::uint32_t>(row, 4, read_1, operation_failure, 0x1e6dc50)) {
                            return false;
                        }
                        if (!data_reference(c, row, 8, read_1, 20, false, 0x1e6dc50, operation_failure)) {
                            return false;
                        }
                    }

                    return true;
                })) {
                    return false;
                }
            }

            return true;
        }
        bool indexed_buffers(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 0, read_2, operation_failure, 0x1e07190)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1e07190)) {
                    return false;
                }
                if (!data_reference(c, v, 0, read_1, 16, false, 0x1e07190, operation_failure, read_buffer)) {
                    return false;
                }
            }

            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(v, 8, read_4, operation_failure, 0x1e07190)) {
                return false;
            }
            if (read_4) {
                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(v, 16, read_3, operation_failure, 0x1e07190)) {
                    return false;
                }
                if (!data_reference(c, v, 8, read_3, 28, false, 0x1e07190, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_6;
            if (!c.field<std::uint64_t>(v, 24, read_6, operation_failure, 0x1e07190)) {
                return false;
            }
            if (read_6) {
                std::uint32_t read_5;
                if (!c.field<std::uint32_t>(v, 20, read_5, operation_failure, 0x1e07190)) {
                    return false;
                }
                if (!data_reference(c, v, 24, read_5 * 2u, 4, false, 0x1e07190, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool indexed_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 8, 40, read_1, operation_failure, 0x1eb8fa0)) {
                return false;
            }
            if (!indexed_buffers(c, read_1, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 48, 16, read_2, operation_failure, 0x1eb8fa0)) {
                return false;
            }
            if (!read_buffer(c, read_2, operation_failure)) {
                return false;
            }

            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(v, 64, read_4, operation_failure, 0x1eb8fa0)) {
                return false;
            }
            if (read_4) {
                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(v, 72, read_3, operation_failure, 0x1eb8fa0)) {
                    return false;
                }
                if (!data_reference(c, v, 64, read_3, 1, false, 0x1eb8fa0, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_6;
            if (!c.field<std::uint64_t>(v, 80, read_6, operation_failure, 0x1eb8fa0)) {
                return false;
            }
            if (read_6) {
                std::int32_t read_5;
                if (!c.field<std::int32_t>(v, 76, read_5, operation_failure, 0x1eb8fa0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        80,
                        static_cast<std::size_t>(static_cast<std::int64_t>(read_5)),
                        16,
                        false,
                        0x1eb8fa0,
                        operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_8;
            if (!c.field<std::uint64_t>(v, 88, read_8, operation_failure, 0x1eb8fa0)) {
                return false;
            }
            if (read_8) {
                std::uint32_t read_7;
                if (!c.field<std::uint32_t>(v, 96, read_7, operation_failure, 0x1eb8fa0)) {
                    return false;
                }
                if (!data_reference(c, v, 88, read_7, 16, false, 0x1eb8fa0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool indexed_asset(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1eb9480)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 136, read_1, operation_failure, 0x1eb9480)) {
                    return false;
                }
                if (!data_reference(c, v, 8, read_1, 144, false, 0x1eb9480, operation_failure, indexed_row)) {
                    return false;
                }
            }

            if (!c.asset_pointer(v, 16, 274, 0x1eb9480, operation_failure)) {
                return false;
            }

            for (const auto at : {104, 120, 40, 56, 72, 88}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!c.subview(v, at, 16, read_3, operation_failure, 0x1eb9480)) {
                    return false;
                }
                if (!modifier_parameters(c, read_3, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool text_pair(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 8, 0x1e79520, operation_failure)) {
                return false;
            }

            return string_field(c, v, 16, 0x1e79520, operation_failure);
        }
        bool text_pair_pointer(Context &c, View v, diagnostics::Failure &operation_failure) {
            return data_reference(c, v, 0, 1, 24, true, 0x1e78e40, operation_failure, text_pair);
        }
        bool text_pair_list(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 16, read_2, operation_failure, 0x1e78cb0)) {
                return false;
            }
            if (read_2) {
                std::int32_t read_1;
                if (!c.field<std::int32_t>(v, 8, read_1, operation_failure, 0x1e78cb0)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        16,
                        static_cast<std::size_t>(static_cast<std::int64_t>(read_1)),
                        8,
                        true,
                        0x1e78cb0,
                        operation_failure,
                        text_pair_pointer)) {
                    return false;
                }
            }

            return true;
        }
        bool storage_file(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {8, 16, 24, 32, 40}) {
                if (!string_field(c, v, at, 0x1ed7d50, operation_failure)) {
                    return false;
                }
            }
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 56, read_2, operation_failure, 0x1ed7d50)) {
                return false;
            }
            if (read_2) {
                std::int32_t read_1;
                if (!c.field<std::int32_t>(v, 52, read_1, operation_failure, 0x1ed7d50)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        56,
                        static_cast<std::size_t>(static_cast<std::int64_t>(read_1)),
                        8,
                        true,
                        0x1ed7d50,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 331, 0x1e78a50, operation_failure);
                })) {
                    return false;
                }
            }

            for (const auto [slot, count_at] : {std::pair{72, 64}, std::pair{88, 80}}) {
                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, slot, read_4, operation_failure, 0x1ed7d50)) {
                    return false;
                }
                if (read_4) {
                    std::int32_t read_3;
                    if (!c.field<std::int32_t>(v, count_at, read_3, operation_failure, 0x1ed7d50)) {
                        return false;
                    }
                    if (!data_reference(c,
                            v,
                            slot,
                            static_cast<std::size_t>(static_cast<std::int64_t>(read_3)),
                            8,
                            true,
                            0x1ed7d50,
                            operation_failure,
                            text_pair_pointer)) {
                        return false;
                    }
                }
            }
            std::uint64_t read_6;
            if (!c.field<std::uint64_t>(v, 104, read_6, operation_failure, 0x1ed7d50)) {
                return false;
            }
            if (read_6) {
                std::int32_t read_5;
                if (!c.field<std::int32_t>(v, 96, read_5, operation_failure, 0x1ed7d50)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        104,
                        static_cast<std::size_t>(static_cast<std::int64_t>(read_5)),
                        8,
                        true,
                        0x1ed7d50,
                        operation_failure)) {
                    return false;
                }
            }

            return string_field(c, v, 144, 0x1ed7d50, operation_failure);
        }
        bool sound_submix(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 204, read_1, operation_failure, 0x1ecd6c0)) {
                return false;
            }
            if (!data_reference(c, v, 8, read_1, 8, false, 0x1ecd6c0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 32, 236, 0x1eba900, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 40, 156, 0x1ec64e0, operation_failure)) {
                return false;
            }

            for (std::size_t at = 48; at <= 96; at += 8) {
                if (!data_reference(c, v, at, 1, 992, true, 0x1ecd6c0, operation_failure)) {
                    return false;
                }
            }
            if (!data_reference(c,
                    v,
                    24,
                    248,
                    8,
                    false,
                    0x1ecd6c0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 203, 0x1ebabe0, operation_failure);
            })) {
                return false;
            }

            for (const auto at : {104, 112}) {
                if (!data_reference(c, v, at, 248, 1, false, 0x1ecd6c0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool composite_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {8, 16, 24}) {
                if (!data_reference(c,
                        v,
                        at,
                        1,
                        168,
                        false,
                        0x1e1f930,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    for (std::size_t at = 8; at < 168; at += 8) {
                        if (!data_reference(c, row, at, 1, 16, false, 0x1e200a0, operation_failure)) {
                            return false;
                        }
                    }
                    return true;
                })) {
                    return false;
                }
            }

            return true;
        }
        bool signed_extent(Context &c,
            View v,
            std::size_t at,
            std::uint32_t rva,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            operation_output = static_cast<std::size_t>(static_cast<std::int64_t>(read_1));
            return true;
        }
        bool script_remap(
            Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, rva)) {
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
        bool conditional_remap(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, 8, read_1, operation_failure, 0x1dcb440)) {
                return false;
            }
            if (read_1 == 2) {
                if (!script_remap(c, v, 0, 0x24da830, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool asm_condition(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::size_t read_1;
            if (!signed_extent(c, v, 12, 0x1dcb440, read_1, operation_failure)) {
                return false;
            }

            return data_reference(c, v, 0, read_1, 12, true, 0x1dcb440, operation_failure, conditional_remap);
        }
        bool asm_row(Context &c, View v, View root, diagnostics::Failure &operation_failure) {
            std::size_t read_1;
            if (!signed_extent(c, v, 88, 0x1dcbcc0, read_1, operation_failure)) {
                return false;
            }
            if (!data_reference(c, v, 0, read_1, 32, false, 0x1dcbcc0, operation_failure, asm_condition)) {
                return false;
            }

            if (!script_remap(c, v, 80, 0x1dcbcc0, operation_failure)) {
                return false;
            }

            std::size_t read_2;
            if (!signed_extent(c, v, 112, 0x1dcbcc0, read_2, operation_failure)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    8,
                    read_2,
                    4,
                    false,
                    0x1dcbcc0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script_remap(c, row, 0, 0x24da830, operation_failure);
            })) {
                return false;
            }

            for (const auto at : {120, 144, 168, 192, 216}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!c.subview(v, at, 24, read_3, operation_failure, 0x1dcbcc0)) {
                    return false;
                }
                if (!asm_condition(c, read_3, operation_failure)) {
                    return false;
                }
            }
            if (!script_remap(c, v, 84, 0x1dcbcc0, operation_failure)) {
                return false;
            }

            if (!script_remap(c, v, 240, 0x1dcbcc0, operation_failure)) {
                return false;
            }

            for (const auto [slot, count_at] : {std::pair{16, 248},
                     std::pair{24, 256},
                     std::pair{32, 264},
                     std::pair{40, 272},
                     std::pair{48, 280},
                     std::pair{56, 288},
                     std::pair{64, 296}}) {
                std::size_t read_4;
                if (!signed_extent(c, v, count_at, 0x1dcbcc0, read_4, operation_failure)) {
                    return false;
                }
                if (!data_reference(c, v, slot, read_4, 12, false, 0x1dcbcc0, operation_failure, conditional_remap)) {
                    return false;
                }
            }
            std::int32_t root_field_68_value;
            if (!c.field<std::int32_t>(root, 68, root_field_68_value, operation_failure, 0x1dcc4a0)) {
                return false;
            }
            switch (root_field_68_value) {
            case 0: {
                if (!data_reference(c,
                        v,
                        72,
                        1,
                        32,
                        false,
                        0x1dcc4a0,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto at : {16, 20, 24}) {
                        if (!script_remap(c, row, at, 0x1dc9ef0, operation_failure)) {
                            return false;
                        }
                    }
                    std::size_t read_1;
                    if (!signed_extent(c, row, 0, 0x1dc9ef0, read_1, operation_failure)) {
                        return false;
                    }

                    return data_reference(c, row, 8, read_1, 16, false, 0x1dc9ef0, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 1: {
                if (!data_reference(c,
                        v,
                        72,
                        1,
                        16,
                        false,
                        0x1dcc4a0,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::size_t read_1;
                    if (!signed_extent(c, row, 4, 0x1dcc5b0, read_1, operation_failure)) {
                        return false;
                    }

                    return data_reference(
                        c, row, 8, read_1, 12, false, 0x1dcc5b0, operation_failure, conditional_remap);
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
        bool ai_asm(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script_remap(c, v, 48, 0x1dcae00, operation_failure)) {
                return false;
            }

            std::size_t read_1_input_value;
            if (!signed_extent(c, v, 52, 0x1dcae00, read_1_input_value, operation_failure)) {
                return false;
            }
            auto read_1 = read_1_input_value;
            if (!data_reference(c,
                    v,
                    8,
                    read_1,
                    304,
                    false,
                    0x1dcae00,
                    operation_failure,
                    [v](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return asm_row(c, row, v, operation_failure);
            })) {
                return false;
            }

            std::size_t read_2;
            if (!signed_extent(c, v, 56, 0x1dcae00, read_2, operation_failure)) {
                return false;
            }

            if (!data_reference(c,
                    v,
                    16,
                    read_2,
                    56,
                    false,
                    0x1dcae00,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(row, 8, 24, read_1, operation_failure, 0x1dcae00)) {
                    return false;
                }
                if (!asm_condition(c, read_1, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(row, 32, 24, read_2, operation_failure, 0x1dcae00)) {
                    return false;
                }
                return asm_condition(c, read_2, operation_failure);
            })) {
                return false;
            }

            std::size_t n;
            if (!signed_extent(c, v, 60, 0x1dcae00, n, operation_failure)) {
                return false;
            }

            if (!data_reference(c, v, 24, n, 16, false, 0x1dcae00, operation_failure)) {
                return false;
            }

            if (!data_reference(c, v, 32, n, 4, false, 0x1dcae00, operation_failure)) {
                return false;
            }

            std::int32_t v_field_68_value;
            if (!c.field<std::int32_t>(v, 68, v_field_68_value, operation_failure, 0x1dcb290)) {
                return false;
            }
            switch (v_field_68_value) {
            case 0: {
            }
            case 2: {
                if (!data_reference(c,
                        v,
                        40,
                        1,
                        16,
                        false,
                        0x1dcb290,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::size_t read_1;
                    if (!signed_extent(c, row, 8, 0x1dc9cf0, read_1, operation_failure)) {
                        return false;
                    }

                    return data_reference(c, row, 0, read_1, 4, false, 0x1dc9cf0, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 1: {
                if (!data_reference(c, v, 40, 1, 1, false, 0x1dcb290, operation_failure)) {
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
        bool counted_data(Context &c,
            View v,
            std::size_t slot,
            std::size_t count_at,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, slot, read_2, operation_failure, rva)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                    return false;
                }
                if (!data_reference(c, v, slot, read_1, stride, false, rva, operation_failure, child)) {
                    return false;
                }
            }

            return true;
        }
        bool hardware_predicate(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {8, 16, 24}) {
                if (!string_field(c, v, at, 0x1ebc3e0, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool hardware_row(Context &ctx, View v, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1e50130, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!counted_data(c,
                        v,
                        0,
                        36,
                        24,
                        0x1e50130,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!counted_data(c, row, 0, 16, 40, 0x1e4f060, operation_failure, hardware_predicate)) {
                        return false;
                    }

                    return counted_data(c, row, 8, 20, 24, 0x1e4f060, operation_failure);
                })) {
                    return false;
                }
                if (!counted_data(c, v, 8, 40, 16, 0x1e50130, operation_failure)) {
                    return false;
                }

                if (!counted_data(c,
                        v,
                        16,
                        44,
                        16,
                        0x1e50130,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return string_field(c, row, 8, 0x1e503e0, operation_failure);
                })) {
                    return false;
                }
                return counted_data(c, v, 24, 48, 56, 0x1e50130, operation_failure, hardware_row);
            }, operation_failure);
        }
        bool hardware_config(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted_data(c, v, 8, 32, 16, 0x1ebc0c0, operation_failure)) {
                return false;
            }

            return counted_data(c, v, 16, 36, 56, 0x1ebc0c0, operation_failure, hardware_row);
        }
        bool hardware_rule(Context &ctx, View v, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ebd690, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(c, v, 24, 0x1ebd690, operation_failure)) {
                    return false;
                }

                if (!counted_data(c, v, 32, 56, 40, 0x1ebd690, operation_failure, hardware_predicate)) {
                    return false;
                }

                return counted_data(c, v, 40, 60, 72, 0x1ebd690, operation_failure, hardware_rule);
            }, operation_failure);
        }
        bool hardware_group(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted_data(c,
                v,
                16,
                12,
                112,
                0x1ebc890,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {8, 24, 40, 56, 72, 88}) {
                    if (!string_field(c, row, at, 0x1ebcfb0, operation_failure)) {
                        return false;
                    }
                }

                return true;
            });
        }
        bool hardware_registry(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted_data(c,
                v,
                16,
                12,
                16,
                0x1ebdd00,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 8, 0x1ebdea0, operation_failure);
            });
        }
        bool hardware_configurator(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted_data(c,
                v,
                16,
                12,
                16,
                0x1ebec00,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return counted_data(c,
                    row,
                    8,
                    4,
                    8,
                    0x1ebeda0,
                    operation_failure,
                    [](Context &c, View name, diagnostics::Failure &operation_failure) -> bool {
                    if (!string_field(c, name, 0, 0x1e722f0, operation_failure)) {
                        return false;
                    }

                    return true;
                });
            });
        }
        bool hardware_tiered_group(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted_data(c,
                v,
                24,
                16,
                32,
                0x1ebe270,
                operation_failure,
                [](Context &c, View tier, diagnostics::Failure &operation_failure) -> bool {
                return counted_data(c,
                    tier,
                    24,
                    20,
                    16,
                    0x1ebce00,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!counted_data(c, row, 8, 4, 72, 0x1ebcbe0, operation_failure, hardware_rule)) {
                        return false;
                    }

                    return true;
                });
            });
        }
        bool keybinds(Context &c, View v, diagnostics::Failure &operation_failure) {
            const auto vector = [&](std::size_t slot,
                                    std::size_t count_at,
                                    std::size_t stride,
                                    diagnostics::Failure &operation_failure,
                                    const Child &child = {}) -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
                return reference_array(
                    c, v, slot, [&](std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_1;
                    if (!c.field<std::uint64_t>(v, count_at, read_1, operation_failure, 0x1ec7e00)) {
                        return false;
                    }
                    operation_output = static_cast<std::size_t>(read_1);
                    return true;
                }, stride, false, 0x1ec7e00, child, validation, operation_failure);
            };
            if (!vector(16,
                    8,
                    128,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1ec7680, operation_failure);
            })) {
                return false;
            }

            if (!vector(32,
                    24,
                    184,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {0, 24}) {
                    if (!string_field(c, row, at, 0x1ec7780, operation_failure)) {
                        return false;
                    }
                }
                return true;
            })) {
                return false;
            }

            if (!vector(48, 40, 2, operation_failure)) {
                return false;
            }

            for (std::size_t at = 64; at < 128; at += 8) {
                if (!string_field(c, v, at, 0x1ec7e00, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        // DLog counts are read only after the original shared-reference inline gate.
        // Reuse the same reference transaction instead of expanding cached objects.
        bool dlog_array(Context &c,
            View v,
            std::size_t slot,
            std::size_t count_at,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(
                c, v, slot, [&](std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!signed_extent(c, v, count_at, rva, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            }, stride, true, rva, child, validation, operation_failure);
        }
        bool dlog_named_value(Context &c, View v, diagnostics::Failure &operation_failure) {
            return string_field(c, v, 0, 0x1e7bc80, operation_failure);
        }
        bool dlog_enum(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1e79cf0, operation_failure)) {
                return false;
            }

            return dlog_array(c,
                v,
                8,
                24,
                16,
                0x1e79cf0,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 8, 0x1e79f70, operation_failure);
            });
        }
        bool dlog_channel(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1e78ec0, operation_failure)) {
                return false;
            }

            if (!dlog_array(c,
                    v,
                    8,
                    16,
                    8,
                    0x1e78ec0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return data_reference(c, row, 0, 1, 16, true, 0x1e795c0, operation_failure, dlog_named_value);
            })) {
                return false;
            }

            return data_reference(c, v, 24, 1, 32, true, 0x1e78ec0, operation_failure, dlog_enum);
        }
        bool dlog_index(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1e7a0d0, operation_failure)) {
                return false;
            }

            return dlog_array(c, v, 8, 16, 8, 0x1e7a0d0, operation_failure);
        }
        bool dlog_column(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1e79830, operation_failure)) {
                return false;
            }

            return data_reference(c, v, 24, 1, 24, true, 0x1e79830, operation_failure, dlog_index);
        }
        bool dlog_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8}) {
                if (!string_field(c, v, at, 0x1e7ae50, operation_failure)) {
                    return false;
                }
            }
            if (!dlog_array(c, v, 16, 24, 32, 0x1e7ae50, operation_failure, dlog_column)) {
                return false;
            }

            return dlog_array(c, v, 32, 40, 8, 0x1e7ae50, operation_failure);
        }
        bool dlog_channel_reference(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!data_reference(c, v, 0, 1, 56, true, 0x1e791b0, operation_failure, dlog_channel)) {
                return false;
            }

            for (const auto at : {8, 24, 40, 56}) {
                if (!string_field(c, v, at, 0x1e791b0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool dlog_event(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8}) {
                if (!string_field(c, v, at, 0x1e7a570, operation_failure)) {
                    return false;
                }
            }
            if (!dlog_array(c,
                    v,
                    16,
                    24,
                    16,
                    0x1e7a570,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {0, 8}) {
                    if (!string_field(c, row, at, 0x1e79b20, operation_failure)) {
                        return false;
                    }
                }
                return true;
            })) {
                return false;
            }

            if (!dlog_array(c, v, 32, 40, 56, 0x1e7a570, operation_failure, dlog_row)) {
                return false;
            }

            if (!dlog_array(c, v, 48, 56, 8, 0x1e7a570, operation_failure)) {
                return false;
            }

            if (!dlog_array(c, v, 64, 72, 32, 0x1e7a570, operation_failure, dlog_column)) {
                return false;
            }

            if (!dlog_array(c, v, 80, 88, 8, 0x1e7a570, operation_failure)) {
                return false;
            }

            if (!dlog_array(c, v, 96, 104, 64, 0x1e7a570, operation_failure, dlog_channel_reference)) {
                return false;
            }

            return string_field(c, v, 120, 0x1e7a570, operation_failure);
        }
        bool dlog_schema(Context &c, View header, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View v;
            if (!c.subview(header, 8, 144, v, operation_failure, 0x1e7b530)) {
                return false;
            }
            if (!string_field(c, v, 0, 0x1e7b670, operation_failure)) {
                return false;
            }

            if (!dlog_array(c, v, 8, 16, 32, 0x1e7b670, operation_failure, dlog_enum)) {
                return false;
            }

            if (!dlog_array(c, v, 24, 32, 56, 0x1e7b670, operation_failure, dlog_channel)) {
                return false;
            }

            if (!dlog_array(c, v, 64, 72, 144, 0x1e7b670, operation_failure, dlog_event)) {
                return false;
            }

            if (!dlog_array(c, v, 80, 88, 8, 0x1e7b670, operation_failure)) {
                return false;
            }

            return dlog_array(c, v, 96, 104, 8, 0x1e7b670, operation_failure);
        }
        bool season(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1e5b1b0)) {
                return false;
            }
            if (read_2) {
                std::size_t read_1_input_value;
                if (!signed_extent(c, v, 24, 0x1e5b1b0, read_1_input_value, operation_failure)) {
                    return false;
                }
                auto read_1 = read_1_input_value;
                if (!data_reference(c,
                        v,
                        8,
                        read_1,
                        56,
                        true,
                        0x1e5b1b0,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto [slot, count_at] : {std::pair{8, 44}, std::pair{16, 48}}) {
                        std::uint64_t read_2;
                        if (!c.field<std::uint64_t>(row, slot, read_2, operation_failure, 0x1e5ad70)) {
                            return false;
                        }
                        if (read_2) {
                            std::size_t read_1;
                            if (!signed_extent(c, row, count_at, 0x1e5ad70, read_1, operation_failure)) {
                                return false;
                            }

                            if (!data_reference(c, row, slot, read_1, 64, true, 0x1e5ad70, operation_failure)) {
                                return false;
                            }
                        }
                    }
                    return true;
                })) {
                    return false;
                }
            }

            for (const auto [slot, count_at, stride] : {std::tuple{16, 28, 12}, std::tuple{40, 32, 16}}) {
                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, slot, read_4, operation_failure, 0x1e5b1b0)) {
                    return false;
                }
                if (read_4) {
                    std::size_t read_3;
                    if (!signed_extent(c, v, count_at, 0x1e5b1b0, read_3, operation_failure)) {
                        return false;
                    }

                    if (!data_reference(c, v, slot, read_3, stride, true, 0x1e5b1b0, operation_failure)) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool sound_names_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1ec7ed0, operation_failure)) {
                return false;
            }

            std::size_t read_1;
            if (!signed_extent(c, v, 8, 0x1ec7ed0, read_1, operation_failure)) {
                return false;
            }

            if (!data_reference(c,
                    v,
                    16,
                    read_1,
                    8,
                    false,
                    0x1ec7ed0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1e07a10, operation_failure);
            })) {
                return false;
            }

            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 8, read_2, operation_failure, 0x1ec7ed0)) {
                return false;
            }
            return data_reference(c, v, 24, read_2, 8, false, 0x1ec7ed0, operation_failure);
        }
        bool sound_names(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, 0, n, operation_failure, 0x1ec29c0)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    8,
                    n,
                    64,
                    false,
                    0x1ec29c0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {8, 16, 24}) {
                    if (!string_field(c, row, at, 0x1ec8100, operation_failure)) {
                        return false;
                    }
                }
                std::uint32_t n;
                if (!c.field<std::uint32_t>(row, 32, n, operation_failure, 0x1ec8100)) {
                    return false;
                }
                if (!data_reference(c, row, 40, n, 32, false, 0x1ec8100, operation_failure, sound_names_row)) {
                    return false;
                }

                if (!data_reference(c, row, 48, n, 8, false, 0x1ec8100, operation_failure)) {
                    return false;
                }

                return data_reference(c, row, 56, n, 4, false, 0x1ec8100, operation_failure);
            })) {
                return false;
            }

            return data_reference(c, v, 16, n, 8, false, 0x1ec29c0, operation_failure);
        }
        bool sound_reflect(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, 16, n, operation_failure, 0x1ec3ca0)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    0,
                    n,
                    32,
                    false,
                    0x1ec3ca0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t n;
                if (!c.field<std::uint32_t>(row, 24, n, operation_failure, 0x1f027f0)) {
                    return false;
                }
                if (!data_reference(c,
                        row,
                        8,
                        n,
                        144,
                        false,
                        0x1f027f0,
                        operation_failure,
                        [](Context &c, View entry, diagnostics::Failure &operation_failure) -> bool {
                    if (!string_field(c, entry, 16, 0x1f02a00, operation_failure)) {
                        return false;
                    }

                    return string_field(c, entry, 24, 0x1f02a00, operation_failure);
                })) {
                    return false;
                }

                return data_reference(c, row, 16, n, 8, false, 0x1f027f0, operation_failure);
            })) {
                return false;
            }
            return data_reference(c, v, 8, n, 8, false, 0x1ec3ca0, operation_failure);
        }
        bool animation_class(Context &c, View v, diagnostics::Failure &operation_failure) {
            const std::size_t shift = v.size == 520 ? 8 : 0;
            const auto anim = [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 6, 0x1df0a90, operation_failure);
            };
            if (!data_reference(c, v, 8, 44, 8, true, 0x1e29940, operation_failure, anim)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!c.subview(v, 208 + shift, 24, row, operation_failure, 0x1e29940)) {
                return false;
            }
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(row, 20, read_1, operation_failure, 0x1e1e9b0)) {
                return false;
            }
            if (!data_reference(c, row, 0, read_1, 8, false, 0x1e1e9b0, operation_failure)) {
                return false;
            }

            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(row, 22, read_2, operation_failure, 0x1e1e9b0)) {
                return false;
            }
            if (!data_reference(c, row, 8, read_2, 8, false, 0x1e1e9b0, operation_failure)) {
                return false;
            }

            if (!data_reference(c, v, 16, 3, 8, true, 0x1e29940, operation_failure, anim)) {
                return false;
            }

            for (const auto at : {336, 344, 352}) {
                if (!c.asset_pointer(v, at + shift, 6, 0x1df0a90, operation_failure)) {
                    return false;
                }
            }
            for (const auto start : {376, 408, 440, 472}) {
                for (std::size_t at = 0; at < 32; at += 8) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                    if (!c.subview(v, start + shift, 32, read_3, operation_failure, 0x1e29940)) {
                        return false;
                    }
                    if (!string_field(c, read_3, at, 0x1ef35b0, operation_failure)) {
                        return false;
                    }
                }
            }
            return data_reference(c,
                v,
                504 + shift,
                3,
                8,
                true,
                0x1e29940,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 215, 0x1ea6a30, operation_failure);
            });
        }
        bool signed_plus_one(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 48, read_2, operation_failure, 0x1e1da80)) {
                return false;
            }
            if (read_2) {
                std::size_t read_1;
                if (!signed_extent(c, v, 56, 0x1e1da80, read_1, operation_failure)) {
                    return false;
                }

                if (!data_reference(c, v, 48, read_1, 2, false, 0x1e1da80, operation_failure)) {
                    return false;
                }
            }

            for (const auto [slot, count_at] : {std::pair{80, 96}, std::pair{72, 120}}) {
                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, slot, read_4, operation_failure, 0x1e1da80)) {
                    return false;
                }
                if (read_4) {
                    std::int32_t read_3;
                    if (!c.field<std::int32_t>(v, count_at, read_3, operation_failure, 0x1e1da80)) {
                        return false;
                    }
                    if (!data_reference(c,
                            v,
                            slot,
                            static_cast<std::size_t>(static_cast<std::int64_t>(read_3) + 1),
                            1,
                            true,
                            0x1e1da80,
                            operation_failure)) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool pose_matching(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t n;
            if (!c.field<std::uint16_t>(v, 24, n, operation_failure, 0x1e95590)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    8,
                    n,
                    4,
                    false,
                    0x1e95590,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script_remap(c, row, 0, 0x24da830, operation_failure);
            })) {
                return false;
            }

            return data_reference(c,
                v,
                16,
                n,
                8,
                false,
                0x1e95590,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 286, 0x1e95d80, operation_failure);
            });
        }
        bool curve(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 16, read_1, operation_failure, 0x1e0c000)) {
                return false;
            }
            return data_reference(c,
                v,
                8,
                read_1,
                32,
                true,
                0x1e0c000,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(row, 8, read_1, operation_failure, 0x1e0bb60)) {
                    return false;
                }
                if (!data_reference(c, row, 0, read_1, 8, true, 0x1e0bb60, operation_failure)) {
                    return false;
                }

                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(row, 12, read_2, operation_failure, 0x1e0bb60)) {
                    return false;
                }
                if (!data_reference(c, row, 16, read_2, 1, true, 0x1e0bb60, operation_failure)) {
                    return false;
                }

                return data_reference(c,
                    row,
                    24,
                    1,
                    24,
                    false,
                    0x1e0bb60,
                    operation_failure,
                    [](Context &c, View body, diagnostics::Failure &operation_failure) -> bool {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(body, 8, read_1, operation_failure, 0x1e0bd80)) {
                        return false;
                    }
                    if (!data_reference(c, body, 16, read_1, 4, true, 0x1e0bd80, operation_failure)) {
                        return false;
                    }

                    return true;
                });
            });
        }
        bool gametype(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {8, 16, 24, 32}) {
                if (!string_field(c, v, at, 0x1e273c0, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 40, 378, 0x1e1ba40, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 48, 110, 0x1dc3710, operation_failure)) {
                return false;
            }

            for (const auto at : {56, 64, 72, 80}) {
                if (!string_field(c, v, at, 0x1e273c0, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 104, 409, 0x1e27b10, operation_failure)) {
                return false;
            }

            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, 112, read_1, operation_failure, 0x1e273c0)) {
                return false;
            }
            if (!data_reference(c,
                    v,
                    120,
                    read_1,
                    24,
                    false,
                    0x1e273c0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 16, 409, 0x1e27b10, operation_failure);
            })) {
                return false;
            }

            std::size_t read_2;
            if (!signed_extent(c, v, 144, 0x1e273c0, read_2, operation_failure)) {
                return false;
            }

            if (!data_reference(c, v, 136, read_2, 1, false, 0x1e273c0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!c.subview(v, 992, 32, read_3, operation_failure, 0x1e273c0)) {
                return false;
            }
            return data_array(c, read_3, operation_failure);
        }
        bool material_uv_animation(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 8, read_2, operation_failure, 0x1e6df50)) {
                return false;
            }
            if (read_2) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1e6df50)) {
                    return false;
                }
                if (!data_reference(c,
                        v,
                        8,
                        read_1,
                        16,
                        true,
                        0x1e6df50,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return counted_data(c, row, 0, 8, 12, 0x1e6e0e0, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
        bool provider_strings(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted_data(c,
                v,
                16,
                24,
                40,
                0x1e28040,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(c, row, 16, 0x1e04ef0, operation_failure)) {
                    return false;
                }

                return string_field(c, row, 24, 0x1e04ef0, operation_failure);
            });
        }
        bool nameplate_settings(Context &c, View v, diagnostics::Failure &operation_failure) {
            const std::size_t shift = v.size == 768 ? 104 : v.size == 728 ? 64 : v.size == 704 ? 40 : 0;
            if (!string_field(c, v, 552 + shift, 0x1ee6890, operation_failure)) {
                return false;
            }

            for (const auto at : {600, 608, 616, 624}) {
                if (!c.asset_pointer(v, at + shift, 14, 0x1e29540, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 632 + shift, 32, read_1, operation_failure, 0x1ee6890)) {
                return false;
            }
            return data_array(c, read_1, operation_failure);
        }
        bool virtual_bytes(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto slot : {8, 16, 24}) {
                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(v, slot, read_2, operation_failure, 0x1e553b0)) {
                    return false;
                }
                if (read_2) {
                    Child child;
                    if (slot == 8) {
                        child = [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            return string_field(c, row, 0, 0x1e07a10, operation_failure);
                        };
                    } else if (slot == 24) {
                        child = [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            return c.asset_pointer(row, 0, 222, 0x1ddd540, operation_failure);
                        };
                    }
                    std::size_t read_1;
                    if (!signed_extent(c, v, 44, 0x1e553b0, read_1, operation_failure)) {
                        return false;
                    }

                    if (!data_reference(
                            c, v, slot, read_1, slot == 16 ? 4 : 8, false, 0x1e553b0, operation_failure, child)) {
                        return false;
                    }
                }
            }
            return c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(v, 32, read_2, operation_failure, 0x1e553b0)) {
                    return false;
                }
                if (read_2) {
                    std::size_t read_1;
                    if (!signed_extent(c, v, 40, 0x1e553b0, read_1, operation_failure)) {
                        return false;
                    }

                    if (!data_reference(c, v, 32, read_1, 1, false, 0x1e553b0, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool conversation(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, 40, read_1, operation_failure, 0x1e0aa00)) {
                return false;
            }
            if (read_1) {
                if (!auxiliary::deferred_array(c,
                        v,
                        40,
                        false,
                        0x1e75540,
                        [v](Context &c,
                            auxiliary::ExtentValue &operation_output,
                            diagnostics::Failure &operation_failure) -> bool {
                    std::uint8_t read_1;
                    if (!c.field<std::uint8_t>(v, 32, read_1, operation_failure, 0x1e75540)) {
                        return false;
                    }
                    operation_output =
                        auxiliary::ExtentValue{read_1, c.alternative(WireLayout::conversation_rows) ? 48u : 32u};
                    return true;
                },
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    const auto tag = row.size == 48 ? 40u : 29u;
                    std::uint8_t read_1;
                    if (!c.field<std::uint8_t>(row, tag, read_1, operation_failure, 0x1e75d70)) {
                        return false;
                    }
                    if (read_1 == 1) {
                        if (!c.asset_pointer(row, 0, 181, 0x1e75a70, operation_failure)) {
                            return false;
                        }
                    }

                    std::uint64_t read_3;
                    if (!c.field<std::uint64_t>(row, 8, read_3, operation_failure, 0x1e75d70)) {
                        return false;
                    }
                    if (read_3) {
                        std::uint8_t read_2;
                        if (!c.field<std::uint8_t>(row, tag + 1, read_2, operation_failure, 0x1e75d70)) {
                            return false;
                        }
                        if (!data_reference(c, row, 8, read_2, 4, false, 0x1e75d70, operation_failure)) {
                            return false;
                        }
                    }

                    return true;
                },
                        operation_failure)) {
                    return false;
                }
            }

            std::uint64_t v_field_8_value;
            if (!c.field<std::uint64_t>(v, 8, v_field_8_value, operation_failure, 0x1e0aa00)) {
                return false;
            }
            if (v_field_8_value) {
                std::uint8_t read_2;
                if (!c.field<std::uint8_t>(v, 34, read_2, operation_failure, 0x1e0aa00)) {
                    return false;
                }
                if (!data_reference(c, v, 8, read_2, 4, false, 0x1e0aa00, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool weapon_tuning_row(Context &c, View row, bool remap_scripts, diagnostics::Failure &operation_failure) {
            if (remap_scripts &&
                (!script_remap(c, row, 16, 0x1f01de0, operation_failure) ||
                    !script_remap(c, row, 20, 0x1f01de0, operation_failure))) {
                return false;
            }

            if (!c.asset_pointer(row, 0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            return c.asset_pointer(row, 8, 136, 0x1dd94d0, operation_failure);
        }

        bool weapon_tunables(Context &c, View v, diagnostics::Failure &operation_failure) {
            // MP 01DC2400 直接读取 0x5568 B。该版本的原注册索引为 337。
            const bool current_root = v.size == 0x5568;
            const bool expanded_root = v.size == 20384;
            const bool compact = v.size == 19432, alternate = v.size != 19368;
            const auto rva = current_root    ? 0x1dc2400u
                : expanded_root              ? 0x1d92530u
                : compact                    ? 0x1eb60c0u
                                             : 0x1f05880u;
            const auto array_rva = current_root ? 0x1dbec90u : 0x1f024e0u;
            const std::size_t tuning_stride = current_root || expanded_root ? 312 : 304;
            const std::size_t tuning_shift = current_root ? 0xb8 : 0;
            const std::size_t middle_shift = current_root ? 0xc0 : expanded_root ? 8 : 0;
            const std::size_t tail_shift = current_root ? 0x818 : expanded_root ? 0x380 : 0;
            const std::size_t table_count_offset = current_root ? 0x53cc
                : expanded_root                                ? 0x4e48
                : compact                                      ? 0x4a94
                : alternate                                    ? 0x4ab4
                                                               : 0x4a64;
            const std::size_t tuning_count_offset = current_root ? 0x5478
                : expanded_root                                 ? 0x4ef4
                : compact                                       ? 0x4b40
                : alternate                                     ? 0x4b60
                                                                : 0x4b0c;
            const auto tuning_row = [current_root](Context &source, View row, diagnostics::Failure &issue) {
                return weapon_tuning_row(source, row, !current_root, issue);
            };
            /// @note 0x4fa0 根的原生校验例程 0x1dc8660 使用 u32@4e48、signed i32@4ef4，
            /// 指针表移至 +1c90，原生逐行校验步长为 0x138；不解释新增标量尾部。
            /// @note 19432B 根的两个计数字段分别为 u32@4A94 与 signed i32@4B40；
            /// 数组门和后续 64 位字节数运算沿用各原生字段读取合同。
            if (!data_reference(c,
                    v,
                    32,
                    1,
                    24,
                    false,
                    rva,
                    operation_failure,
                    [](Context &c, View data, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!signed_extent(c, data, 8, 0x1decde0, read_1, operation_failure)) {
                    return false;
                }

                return data_reference(c, data, 0, read_1, 4, false, 0x1decde0, operation_failure);
            })) {
                return false;
            }

            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !reference_array(c,
                    v,
                    0x1c88 + middle_shift,
                    [&](std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, table_count_offset, read_1, operation_failure, rva)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    2,
                    true,
                    rva,
                    {},
                    validated_view,
                    operation_failure)) {
                return false;
            }
            for (const auto at : {0x1c78, 0x1c80}) {
                if (!c.asset_pointer(v, at + tuning_shift, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t block = 0; block < 19; ++block) {
                const std::size_t block_offset = current_root ? 0xc78 + block * 0xb8 : 0xc58 + block * 0xb0;
                for (std::size_t within = 0; within < 7; ++within) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, block_offset + within * 8, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
            }
            for (const auto at : {0x1970, 0x19b0, 0x19f8, 0x1a38, 0x1a80, 0x1ac0, 0x1b08, 0x1b48}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View body;
                if (!c.subview(v, at + tuning_shift, 64, body, operation_failure, rva)) {
                    return false;
                }
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(body, 52, read_1, operation_failure, array_rva)) {
                    return false;
                }
                if (!data_reference(c, body, 0, read_1, 4, true, array_rva, operation_failure)) {
                    return false;
                }

                std::uint32_t count;
                if (!c.field<std::uint32_t>(body, 56, count, operation_failure, array_rva)) {
                    return false;
                }
                for (const auto slot : {8, 16}) {
                    if (!data_reference(c, body, slot, count, 4, true, array_rva, operation_failure)) {
                        return false;
                    }
                }
            }
            if (!data_reference(c, v, 0x1b88 + tuning_shift, 38, tuning_stride, true, rva, operation_failure, tuning_row)) {
                return false;
            }

            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !reference_array(c,
                    v,
                    0x1b90 + tuning_shift,
                    [&](std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!signed_extent(c, v, tuning_count_offset, rva, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            }, 8, true, rva, [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return data_reference(c,
                    row,
                    0,
                    1,
                    tuning_stride,
                    true,
                    current_root ? 0x1dbe560u : 0x1f01de0u,
                    operation_failure,
                    tuning_row);
            }, validated_view, operation_failure)) {
                return false;
            }
            const auto legacy_companion_row = [](Context &source, View row, diagnostics::Failure &issue) {
                return script_remap(source, row, 0, 0x24da830, issue);
            };
            const Child companion_row = current_root ? Child{} : Child{legacy_companion_row};
            for (const auto slot : {0x1b98, 0x1ba0, 0x1ba8, 0x1bb0}) {
                if (!data_reference(c,
                        v,
                        slot + tuning_shift,
                        38,
                        32,
                        true,
                        rva,
                        operation_failure,
                        companion_row)) {
                    return false;
                }
            }
            for (const auto at : {0x1e78, 0x1e80, 0x1e88, 0x1e90}) {
                if (!c.asset_pointer(v, at + middle_shift, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x1ee8, 0x1ef0, 0x1f80, 0x1f88}) {
                if (!c.asset_pointer(v, at + middle_shift, 86, 0x1dce540, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View body;
            if (!c.subview(v, 0x40e8 + tail_shift, 360, body, operation_failure, rva)) {
                return false;
            }
            for (const auto at :
                {0xb0, 0xb8, 0xc0, 0xd8, 0xe0, 0xe8, 0x100, 0x108, 0x110, 0x128, 0x130, 0x138, 0x150, 0x158, 0x160}) {
                if (!c.asset_pointer(body, at, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x42c0, 0x42c8, 0x42d0, 0x42d8}) {
                if (!c.asset_pointer(v, at + tail_shift, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool read_feature_data_array(Context &c, View v, diagnostics::Failure &operation_failure) {
        return data_array(c, v, operation_failure);
    }
    bool structured_supports(std::uint32_t kind) {
        if (kind == 107 || kind == 135 || kind == 147 || kind == 176 || kind == 179 || kind == 271 || kind == 272 ||
            kind == 273 || kind == 368 || kind == 383 || kind == 404 || kind == map_editor_part_list_kind ||
            kind == map_editor_part_kind) {
            return true;
        }
        return kind == 143 || kind == 104 || kind == 170 || kind == 205 || kind == 290 || kind == 303 || kind == 22 ||
            kind == 24 || kind == 25 || kind == 26 || kind == 27 || kind == 52 || kind == 54 || kind == 66 ||
            kind == 71 || kind == 72 || kind == 83 || kind == 84 || kind == 85 || kind == 95 || kind == 110 ||
            kind == 131 || kind == 136 || kind == 154 || kind == 156 || kind == 160 || kind == 164 || kind == 167 ||
            kind == 178 || kind == 181 || kind == 189 || kind == 190 || kind == 202 || kind == 203 || kind == 206 ||
            kind == 214 || kind == 218 || kind == 219 || kind == 223 || kind == 224 || kind == 231 || kind == 234 ||
            kind == 250 || kind == 262 || kind == 274 || kind == 287 || kind == 292 || kind == 293 || kind == 294 ||
            kind == 295 || kind == 297 || kind == 300 || kind == 314 || kind == 331 || kind == 334 || kind == 340 ||
            kind == 349 || kind == 352 || kind == 402 || kind == 403 || kind == sound_tag_registry_kind ||
            kind == sound_tag_package_kind || kind == 162 || kind == 232 || kind == 379 || kind == 395 || kind == 130 ||
            kind == 144 || kind == sound_hdr_envelope_kind;
    }
    bool walk_structured(Context &ctx, diagnostics::Failure &operation_failure) {
        const auto kind = ctx.kind;
        if (!structured_supports(kind)) {
            operation_failure = ctx.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.structured.structured_reader_has_not_yet_been_migrated"));
            return false;
        }
        std::size_t size = 64;
        // MP26与27共享72B根/count38；SP保留64B根/count34。
        if ((kind == 26 || kind == 27) && ctx.alternative(WireLayout::soundbank_root72)) {
            size = 72;
        }
        if (kind == sound_tag_registry_kind) {
            size = ctx.alternative(WireLayout::sound_tag_registry_compact) ? 16 : 40;
        }
        if (kind == sound_tag_package_kind) {
            size = 24;
        }
        if (kind == 162 || kind == 379 || kind == 395) {
            size = 24;
        }
        if (kind == 232) {
            size = 32;
        }
        if (kind == 144) {
            size = 26320;
        }
        if (kind == 130) {
            size = 152;
        }
        if (kind == 402) {
            size = ctx.alternative(WireLayout::sound_tag_manager) ? 32 : 16;
        }
        if (kind == 231) {
            size = 120;
        }
        if (kind == 143) {
            size = 0x530;
        }
        if (kind == 104) {
            size = 24;
        }
        if (kind == 205) {
            size = 136;
        }
        if (kind == 303) {
            size = 56;
        }
        if (kind == 234) {
            size = ctx.alternative(WireLayout::sound_master_preset) ? 6840 : 6832;
        }
        if (kind == 293) {
            size = ctx.alternative(WireLayout::ambient_element) ? 40 : 48;
        }
        if (kind == 403) {
            size = ctx.alternative(WireLayout::threat_type72) ? 72 : ctx.alternative(WireLayout::threat_type) ? 80 : 64;
        }
        switch (kind) {
        case sound_hdr_envelope_kind: {
            size = ctx.alternative(WireLayout::sound_hdr_envelope_root32) ? 32 : 16;
            break;
        }
        case 147:
            size = 176;
            break;
        case 368:
            size = 24;
            break;
        case 383:
            size = 40;
            break;
        case map_editor_part_list_kind:
            size = 56;
            break;
        case map_editor_part_kind:
            size = 80;
            break;
        case 107: {
            size = 48;
            break;
        }
        case 135:
        case 271: {
            size = 40;
            break;
        }
        case 176:
        case 179:
        case 272: {
            size = 24;
            break;
        }
        case 273: {
            size = 32;
            break;
        }
        case 404: {
            size = ctx.alternative(WireLayout::fire_reactive_package) ? 40 : 16;
            break;
        }
        case 110: {
        }
        case 178: {
        }
        case 300: {
            size = 48;
            break;
        }
        case 156: {
            size = ctx.alternative(WireLayout::modifier_root216) ? 216 : 200;
            break;
        }
        case 66: {
        }
        case 160: {
        }
        case 181: {
        }
        case 292: {
            size = 40;
            break;
        }
        case 71:
        case 72: {
            size = 96;
            break;
        }
        case 24: {
        }
        case 25: {
        }
        case 189: {
        }
        case 218: {
        }
        case 219: {
        }
        case 331: {
        }
        case 349: {
        }
        case 294: {
        }
        case 314: {
            size = 24;
            break;
        }
        case 84: {
            size = 224;
            break;
        }
        case 95: {
            size = 80;
            break;
        }
        case 54: {
            size = ctx.alternative(WireLayout::gesture_root520) ? 520 : 512;
            break;
        }
        case 164: {
            size = 128;
            break;
        }
        case 274: {
            size = 264;
            break;
        }
        case 136: {
        }
        case 167: {
        }
        case 287: {
        }
        case 295: {
        }
        case 297: {
            size = 32;
            break;
        }
        case 154: {
            size = 1048;
            break;
        }
        case 190: {
            size = ctx.alternative(WireLayout::nameplate_root768) ? 768
                : ctx.alternative(WireLayout::nameplate) ? (ctx.alternative(WireLayout::nameplate_expanded) ? 728 : 704)
                                                         : 664;
            break;
        }
        case 202: {
            size = 216;
            break;
        }
        case 203: {
            size = 160;
            break;
        }
        case 206: {
            size = ctx.alternative(WireLayout::spawn_influencer_root16) ? 16 : 112;
            break;
        }
        case 214: {
            size = 56;
            break;
        }
        case 223: {
            size = 184;
            break;
        }
        case 340: {
            size = ctx.alternative(WireLayout::weapon_tunables_root21864) ? 0x5568
                : ctx.alternative(WireLayout::weapon_tunables_root20384) ? 20384
                : ctx.alternative(WireLayout::weapon_tunables)
                ? (ctx.alternative(WireLayout::weapon_compact_tunables) ? 19432 : 19472)
                : 19368;
            break;
        }
        case 83: {
            size = ctx.alternative(WireLayout::camera_root1472)   ? 1472
                : ctx.alternative(WireLayout::camera_root1280) ? 1280
                : ctx.alternative(WireLayout::camera) ? (ctx.alternative(WireLayout::camera_compact_tail) ? 984 : 992)
                                                      : 928;
            break;
        }
        case 85: {
            size = 72;
            break;
        }
        case 334: {
            size = 1712;
            break;
        }
        case 131: {
            size = 136;
            break;
        }
        case 250: {
            size = ctx.alternative(WireLayout::vehicle_tunables_root728) ? 728 : 688;
            break;
        }
        case 262: {
            size = 16;
            break;
        }
        case 52: {
            size = ctx.alternative(WireLayout::postfx_root17a18) ? 0x17a18
                : ctx.alternative(WireLayout::postfx_root179f8) ? 0x179f8
                : ctx.alternative(WireLayout::postfx_bundle)    ? 0x179f0
                                                                : 0x179e0;
            break;
        }
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (diagnostics::Failure validation_failure;
            !ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case sound_hdr_envelope_kind: {
                // 0x1d79f50 的两表共用 +0x18 的无符号计数。
                return header.size == 16 ||
                    (field_array(c, header, 8, Count::U16(0x18), 2, false, 0x1d7a03c, operation_failure) &&
                        field_array(c, header, 16, Count::U16(0x18), 1, false, 0x1d7a0a0, operation_failure));
            }
            case 107:
                // MP 1C257E0 / SP 1D6CDD0：先处理类型 54 槽，随后处理根字符串。
                return c.asset_pointer(header, 16, 54, 0x1d6cdd0, operation_failure) &&
                    string_field(c, header, 8, 0x1d6cb90, operation_failure);
            case 135:
                return physics_bone_graph(c, header, operation_failure);
            case 176:
                return field_array(c, header, 16, Count::U8(8), 8, false, 0x1e11c50, operation_failure);
            case 179:
                return string_field(c, header, 16, 0x1e60720, operation_failure);
            case 271:
                return ai_sound_alias_table(c, header, operation_failure);
            case 272:
                return ai_routine(c, header, operation_failure);
            case 273:
                return ai_action_settings(c, header, operation_failure);
            case 147:
                return radiant_telemetry(c, header, operation_failure);
            case 368:
                return build_digest(c, header, operation_failure);
            case 383:
                return visual_script(c, header, operation_failure);
            case map_editor_part_list_kind:
            case map_editor_part_kind:
                return map_editor_part(c, header, kind == map_editor_part_list_kind, operation_failure);
            case 404:
                return header.size == 16 || fire_reactive_package(c, header, operation_failure);
            case sound_tag_registry_kind: {
                if (!sound_tag_registry(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case sound_tag_package_kind: {
                if (!sound_tag_package(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 162: {
                if (!hardware_configurator(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 232: {
                if (!hardware_tiered_group(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 379: {
                if (!hardware_group(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 395: {
                if (!hardware_registry(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 144: {
                if (!keybinds(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 130: {
                if (!dlog_schema(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 402: {
                if (!sound_tag_manager(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 234: {
                if (header.size == 6840) {
                    if (!string_field(c, header, 6832, 0x1f39880, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 293: {
                if (header.size == 48) {
                    std::uint64_t present;
                    if (!c.field<std::uint64_t>(header, 32, present, operation_failure, 0x1ebc6f0)) {
                        return false;
                    }
                    if (present) {
                        std::uint32_t read_2;
                        if (!c.field<std::uint32_t>(header, 40, read_2, operation_failure, 0x1ebc6f0)) {
                            return false;
                        }
                        if (!data_reference(c, header, 32, read_2, 4, false, 0x1ebc6f0, operation_failure)) {
                            return false;
                        }
                    }
                }
                break;
            }
            case 403: {
                if (!threat_type(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 224: {
                if (!reactive_operator(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 231: {
                if (!generic_blueprint(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 143: {
                if (!water_buoyancy(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 104: {
                if (!c.asset_pointer(header, 8, 73, 0x1e52070, operation_failure)) {
                    return false;
                }

                break;
            }
            case 170: {
                for (const auto [slot, count_at, stride] :
                    {std::tuple{8, 48, 1}, std::tuple{16, 52, 8}, std::tuple{24, 56, 4}}) {
                    std::uint32_t read_4;
                    if (!c.field<std::uint32_t>(header, count_at, read_4, operation_failure, 0x1fa6490)) {
                        return false;
                    }
                    if (!data_reference(c, header, slot, read_4, stride, false, 0x1fa6490, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(header, 32, 8, 0x1e47990, operation_failure)) {
                    return false;
                }

                break;
            }
            case 205: {
                for (std::size_t slot = 8; slot <= 128; slot += 8) {
                    if (!c.asset_pointer(header, slot, 58, 0x1e5afe0, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 290: {
                if (!c.asset_pointer(header, 8, 113, 0x1e63cb0, operation_failure)) {
                    return false;
                }

                for (const auto slot : {16, 24}) {
                    if (!c.asset_pointer(header, slot, 8, 0x1e47990, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!c.subview(header, 32, 32, read_6, operation_failure, 0x1f15040)) {
                    return false;
                }
                if (!data_array(c, read_6, operation_failure)) {
                    return false;
                }

                break;
            }
            case 303: {
                for (const auto slot : {8, 16}) {
                    if (!c.asset_pointer(header, slot, 58, 0x1e5afe0, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
                if (!c.subview(header, 24, 32, read_8, operation_failure, 0x1f15040)) {
                    return false;
                }
                if (!data_array(c, read_8, operation_failure)) {
                    return false;
                }

                break;
            }
            case 110: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_10;
                if (!c.subview(header, 0x10, 32, read_10, operation_failure, 0x1dc3710)) {
                    return false;
                }
                if (!data_array(c, read_10, operation_failure)) {
                    return false;
                }

                break;
            }
            case 156: {
                if (!modifier(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 66: {
                if (!string_table(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 71:
            case 72: {
                if (!lua_file(c, header, kind, operation_failure)) {
                    return false;
                }

                break;
            }
            case 218: {
                if (!material_tint_animation(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 274: {
                if (!indexed_asset(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 202: {
                if (!sound_submix(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 203: {
                if (!storage_file(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 297: {
                if (!composite_rows(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 331: {
                if (!text_pair_list(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 22: {
                for (const auto [slot, count_at] :
                    {std::pair{0, 40}, std::pair{8, 44}, std::pair{16, 48}, std::pair{24, 52}, std::pair{32, 56}}) {
                    if (!counted_data(c,
                            header,
                            slot,
                            count_at,
                            8,
                            0x1ec1a10,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return c.asset_pointer(row, 0, 216, 0x1ebf3b0, operation_failure);
                    })) {
                        return false;
                    }
                }
                break;
            }
            case 24: {
                if (!sound_names(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 25: {
                if (!sound_reflect(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 95: {
                if (!ai_asm(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 160: {
                if (!hardware_config(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 178: {
                if (!season(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 54: {
                if (!animation_class(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 164: {
                if (!signed_plus_one(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 287: {
                if (!pose_matching(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 136: {
                if (!curve(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 154: {
                if (!gametype(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 219: {
                if (!material_uv_animation(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 84: {
                if (!c.asset_pointer(header, 8, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 189: {

                std::uint64_t header_data_token_1e69ad0;
                if (!c.field<std::uint64_t>(header, 8, header_data_token_1e69ad0, operation_failure, 0x1e69ad0)) {
                    return false;
                }
                if (header_data_token_1e69ad0) {
                    std::uint32_t read_13;
                    if (!c.field<std::uint32_t>(header, 16, read_13, operation_failure, 0x1e69ad0)) {
                        return false;
                    }
                    if (!data_reference(c,
                            header,
                            8,
                            read_13,
                            136,
                            true,
                            0x1e69ad0,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return c.asset_pointer(row, 128, 136, 0x1dd94d0, operation_failure);
                    })) {
                        return false;
                    }
                }

                break;
            }
            case 206: {
                if (header.size == 16) {
                    break;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_16;
                if (!c.subview(header, 16, 16, read_16, operation_failure, 0x1e94ae0)) {
                    return false;
                }
                if (!modifier_parameters(c, read_16, operation_failure)) {
                    return false;
                }

                break;
            }
            case 167: {
                if (!provider_strings(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 181: {
                if (!c.asset_pointer(header, 8, 181, 0x1e0aef0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 190: {
                if (!nameplate_settings(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 223: {
                if (!virtual_bytes(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 214: {
                if (!conversation(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 295: {
                for (const auto at : {8, 16, 24}) {
                    if (!c.asset_pointer(header, at, 193, 0x1ddf750, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 340: {
                if (!weapon_tunables(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 83: {
                // MP 01ca11e0–01ca12d5：0x5c0 根按原顺序读取七个 16 字节参数头。
                constexpr std::array current_slots{0x40u, 0x58u, 8u, 0x3c0u, 0x3d0u, 0x4c8u, 0x4d8u};
                const auto first_tail = header.size == 1280 ? 0x390u : header.size >= 984 ? 0x290u : 0x270u;
                const auto second_tail = header.size == 1280 ? 0x470u : header.size >= 984 ? 0x350u : 0x328u;
                const std::array previous_slots{0x40u, 0x58u, 8u, first_tail, second_tail};
                const bool expanded = header.size == 1472;
                const auto slots = expanded
                    ? std::span<const unsigned>{current_slots} : std::span<const unsigned>{previous_slots};
                const auto reader = expanded ? 0x1ca11e0u : 0x1e630a0u;
                for (const auto at : slots) {
                    View parameters;
                    if (!c.subview(header, at, 16, parameters, operation_failure, reader)) {
                        return false;
                    }
                    if (!modifier_parameters(c, parameters, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 349: {

                std::uint64_t header_data_token_1ebede0;
                if (!c.field<std::uint64_t>(header, 8, header_data_token_1ebede0, operation_failure, 0x1ebede0)) {
                    return false;
                }
                if (header_data_token_1ebede0) {
                    std::uint32_t read_21;
                    if (!c.field<std::uint32_t>(header, 16, read_21, operation_failure, 0x1ebede0)) {
                        return false;
                    }
                    if (!data_reference(c,
                            header,
                            8,
                            read_21,
                            24,
                            false,
                            0x1ebede0,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        std::uint64_t read_2;
                        if (!c.field<std::uint64_t>(row, 8, read_2, operation_failure, 0x1ebef70)) {
                            return false;
                        }
                        if (read_2) {
                            std::uint32_t read_1;
                            if (!c.field<std::uint32_t>(row, 16, read_1, operation_failure, 0x1ebef70)) {
                                return false;
                            }
                            if (!data_reference(c, row, 8, read_1, 16, false, 0x1ebef70, operation_failure)) {
                                return false;
                            }
                        }

                        return true;
                    })) {
                        return false;
                    }
                }

                break;
            }
            case 131: {
                std::array<std::uint32_t, 6> n;
                for (std::size_t i = 0; i < 6; ++i) {
                    std::uint32_t read_24;
                    if (!c.field<std::uint32_t>(header, 108 + i * 4, read_24, operation_failure, 0x1e61190)) {
                        return false;
                    }
                    n[i] = read_24;
                }
                std::size_t i = 0;
                for (const auto [slot, stride] : {std::pair{8, 32},
                         std::pair{16, 12},
                         std::pair{24, 368},
                         std::pair{32, 128},
                         std::pair{40, 4},
                         std::pair{48, 4},
                         std::pair{56, 12}}) {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!array(c,
                            header,
                            slot,
                            n[i ? i - 1 : 0],
                            stride,
                            false,
                            0x1e61190,
                            operation_checked_value,
                            operation_failure)) {
                        return false;
                    }

                    ++i;
                }
                break;
            }
            case 300: {
                for (const auto at : {32, 40}) {
                    if (!c.asset_pointer(header, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 292: {

                std::uint64_t header_data_token_1ebc200;
                if (!c.field<std::uint64_t>(header, 8, header_data_token_1ebc200, operation_failure, 0x1ebc200)) {
                    return false;
                }
                if (header_data_token_1ebc200) {
                    std::uint32_t read_27;
                    if (!c.field<std::uint32_t>(header, 16, read_27, operation_failure, 0x1ebc200)) {
                        return false;
                    }
                    if (!data_reference(c,
                            header,
                            8,
                            read_27,
                            16,
                            false,
                            0x1ebc200,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return c.asset_pointer(row, 0, 293, 0x1ebc490, operation_failure);
                    })) {
                        return false;
                    }
                }

                break;
            }
            case 85: {
                for (const auto at : {16, 24, 32, 40, 48}) {
                    if (!c.asset_pointer(header, at, 86, 0x1dce540, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 334: {
                constexpr auto rva = 0x1ee6170;
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_32;
                if (!c.subview(header, 8, 32, read_32, operation_failure, rva)) {
                    return false;
                }
                if (!data_array(c, read_32, operation_failure)) {
                    return false;
                }

                const auto raw = [&](std::size_t slot,
                                     std::size_t at,
                                     std::uint64_t stride,
                                     diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(header, slot, read_2, operation_failure, rva)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint64_t read_1;
                        if (!c.field<std::uint64_t>(header, at, read_1, operation_failure, rva)) {
                            return false;
                        }
                        if (!data_reference(c, header, slot, read_1 * stride, 1, false, rva, operation_failure)) {
                            return false;
                        }
                    }

                    return true;
                };
                if (!raw(48, 40, 16, operation_failure)) {
                    return false;
                }

                std::uint64_t header_string_array_token;
                if (!c.field<std::uint64_t>(header, 64, header_string_array_token, operation_failure, rva)) {
                    return false;
                }
                if (header_string_array_token) {
                    std::uint64_t read_33;
                    if (!c.field<std::uint64_t>(header, 56, read_33, operation_failure, rva)) {
                        return false;
                    }
                    if (!data_reference(c,
                            header,
                            64,
                            read_33,
                            8,
                            false,
                            rva,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return string_field(c, row, 0, 0x1ee6620, operation_failure);
                    })) {
                        return false;
                    }
                }

                for (const auto [slot, at, stride] : {std::tuple{80, 72, 4},
                         std::tuple{96, 88, 8},
                         std::tuple{112, 104, 4},
                         std::tuple{128, 120, 208},
                         std::tuple{144, 136, 8},
                         std::tuple{160, 152, 8}}) {
                    if (!raw(slot, at, stride, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 52: {
                for (const auto at : {0x1fa0, 0x1fa8}) {
                    if (!c.asset_pointer(header, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(header, 0x178c0, 49, 0x1e34b00, operation_failure)) {
                    return false;
                }

                if (header.size == 0x17a18) {
                    // 1CE20D0 / 2096F80 的新版尾部按此顺序读取五个图像。
                    for (const auto at : {0x179e8, 0x179f0, 0x179f8, 0x17a00, 0x17a08}) {
                        if (!c.asset_pointer(header, at, 14, 0x1c66440, operation_failure)) {
                            return false;
                        }
                    }
                } else {
                    const auto shift = header.size >= 0x179f0 ? 0x10u : 0u;
                    for (const auto at : {0x179b8, 0x179c0, 0x179c8, 0x179d0}) {
                        if (!c.asset_pointer(header, at + shift, 14, 0x1dc1680, operation_failure)) {
                            return false;
                        }
                    }
                }
                break;
            }
            case 314: {

                std::uint64_t header_data_token_1ec7960;
                if (!c.field<std::uint64_t>(header, 8, header_data_token_1ec7960, operation_failure, 0x1ec7960)) {
                    return false;
                }
                if (header_data_token_1ec7960) {
                    std::uint32_t read_37;
                    if (!c.field<std::uint32_t>(header, 16, read_37, operation_failure, 0x1ec7960)) {
                        return false;
                    }
                    if (!data_reference(c,
                            header,
                            8,
                            read_37,
                            96,
                            false,
                            0x1ec7960,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        for (const auto [slot, count, stride] : {std::tuple{8, 60, 120},
                                 std::tuple{16, 61, 120},
                                 std::tuple{24, 62, 120},
                                 std::tuple{32, 61, 1}}) {
                            std::uint64_t read_2;
                            if (!c.field<std::uint64_t>(row, slot, read_2, operation_failure, 0x1ec7c90)) {
                                return false;
                            }
                            if (read_2) {
                                std::uint8_t read_1;
                                if (!c.field<std::uint8_t>(row, count, read_1, operation_failure, 0x1ec7c90)) {
                                    return false;
                                }
                                if (!data_reference(
                                        c, row, slot, read_1, stride, false, 0x1ec7c90, operation_failure)) {
                                    return false;
                                }
                            }
                        }
                        return true;
                    })) {
                        return false;
                    }
                }

                break;
            }
            case 294: {
                // MP 1D27F80 的实际来源按u32计数读取2N；后续1D46B70为N。
                // 两种均保留原生不带fresh门的08引用，由完整记录范围核验。
                std::uint64_t header_data_token_1ec0a60;
                if (!c.field<std::uint64_t>(header, 8, header_data_token_1ec0a60, operation_failure, 0x1ec0a60)) {
                    return false;
                }
                if (header_data_token_1ec0a60) {
                    std::uint32_t read_41;
                    if (!c.field<std::uint32_t>(header, 16, read_41, operation_failure, 0x1ec0a60)) {
                        return false;
                    }
                    const auto stride = read_41 && c.alternative(WireLayout::sound_full_occlusion_pairs) ? 2 : 1;
                    if (!data_reference(c, header, 8, read_41, stride, false, 0x1ec0a60, operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 352: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_46;
                if (!c.subview(header, 8, 32, read_46, operation_failure, 0x1ee6de0)) {
                    return false;
                }
                if (!data_array(c, read_46, operation_failure)) {
                    return false;
                }

                std::uint64_t header_data_token_1ee6de0;
                if (!c.field<std::uint64_t>(header, 56, header_data_token_1ee6de0, operation_failure, 0x1ee6de0)) {
                    return false;
                }
                if (header_data_token_1ee6de0) {
                    std::uint64_t read_47;
                    if (!c.field<std::uint64_t>(header, 48, read_47, operation_failure, 0x1ee6de0)) {
                        return false;
                    }
                    if (!data_reference(
                            c, header, 56, read_47 * std::uint64_t{4}, 1, false, 0x1ee6de0, operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 262: {
                if (!data_reference(c,
                        header,
                        8,
                        1,
                        16,
                        false,
                        0x1dd3e30,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::size_t read_1_input_value;
                    if (!signed_extent(c, row, 8, 0x1dd3fc0, read_1_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_1 = read_1_input_value;
                    return data_reference(c,
                        row,
                        0,
                        read_1,
                        40,
                        false,
                        0x1dd3fc0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                        std::size_t read_1;
                        if (!signed_extent(c, v, 8, 0x1f2dce0, read_1, operation_failure)) {
                            return false;
                        }

                        return data_reference(c, v, 0, read_1, 16, true, 0x1f2dce0, operation_failure);
                    });
                })) {
                    return false;
                }
                break;
            }
            case 250: {
                for (const auto at : {8, 16}) {
                    if (!c.asset_pointer(header, at, 250, 0x1ee94a0, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(header, 24, 83, 0x1df9040, operation_failure)) {
                    return false;
                }

                // MP728B根包含六处内嵌16B读取，不能沿用SP688B的五处位置。
                constexpr std::size_t expanded_offsets[] = {0x58, 0x70, 0x88, 0xb0, 0xe8, 0x2c8};
                constexpr std::size_t compact_offsets[] = {0x58, 0x70, 0x88, 0xc8, 0x2a0};
                const auto modifier_offsets = header.size == 728 ? std::span<const std::size_t>(expanded_offsets)
                                                                 : std::span<const std::size_t>(compact_offsets);
                for (const auto at : modifier_offsets) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_50;
                    if (!c.subview(header, at, 16, read_50, operation_failure, 0x1ef21f0)) {
                        return false;
                    }
                    if (!modifier_parameters(c, read_50, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            default: {
                if (!soundbank(c, header, kind == 26, operation_failure)) {
                    return false;
                }

                break;
            }
            }
            return true;
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
