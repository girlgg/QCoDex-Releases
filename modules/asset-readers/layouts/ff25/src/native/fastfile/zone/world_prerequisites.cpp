#include <qcodex/localization/message.hpp>
// Literal map prerequisite inputs; original deferred-count rules are shared.
#include "auxiliary.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using auxiliary::counted;
        using auxiliary::deferred_array;
        using auxiliary::ExtentValue;
        using auxiliary::signed_list;
        bool text(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return string_field(c, v, at, rva, operation_failure);
        }
        bool script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, 0x24da830)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, at)) {
                return false;
            }
            c.edit(c.data.script_string_sources, {v.allocation, v.offset + at}) =
                (std::uint64_t(read_2) << 32) | read_1;
            return true;
        }
        bool ai_group(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool ai_impact(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool ai_script_group(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool ai_settings(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool ai_type(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool character(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool character_pointer(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool character_string(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool character_variant(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool character_variant_value(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool dismemberment(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool dismemberment_group(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool dismemberment_materials(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool dismemberment_pair(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool gameprops(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool impact_effects(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabone_byte(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabone_selector(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabone_byte_group(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabone_group(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabone_pointer(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool metabones(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool script_row(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool ai_group(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            if (!signed_list(ctx, row, 0, 0x14, 8, 0x1dc9040, character_pointer, operation_failure)) {
                return false;
            }

            return signed_list(ctx, row, 8, 0x14, 4, 0x1dc9040, {}, operation_failure);
        }
        bool ai_impact(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            const bool expanded = header.size == 88;
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t slot = 8; slot <= (expanded ? 0x40u : 0x30u); slot += 8) {
                    if (!ctx.asset_pointer(header, slot, 58, expanded ? 0x1e5afe0 : 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                return counted(ctx,
                    header,
                    expanded ? 0x48 : 0x38,
                    expanded ? 0x50 : 0x40,
                    expanded ? 72 : 56,
                    false,
                    expanded ? 0x1e38cf0 : 0x1dd0710,
                    operation_failure,
                    impact_effects);
            }, operation_failure);
        }
        bool ai_script_group(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            if (!script(ctx, row, 0x10, operation_failure)) {
                return false;
            }

            return signed_list(ctx, row, 8, 0x14, 4, 0x1dc9570, script_row, operation_failure);
        }
        bool ai_settings(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(row, 0, 289, 0x1dcf1e0, operation_failure);
        }
        bool ai_type(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                for (const auto [slot, kind, rva] : {
                         std::tuple{0x40, 194, 0x1dc7fe0},
                         std::tuple{0x48, 366, 0x1dc8240},
                         std::tuple{0x50, 199, 0x1dc84a0},
                         std::tuple{0x58, 197, 0x1dc8700},
                         std::tuple{0x60, 58, 0x1df1a50},
                         std::tuple{0x68, 58, 0x1df1a50},
                         std::tuple{0x70, 213, 0x1dc8a00},
                     }) {
                    if (!ctx.asset_pointer(header, slot, kind, rva, operation_failure)) {
                        return false;
                    }
                }
                if (!text(ctx, header, 0x78, 0x1dc7af0, operation_failure)) {
                    return false;
                }

                if (!script(ctx, header, 0x108, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(header, 0x80, 124, 0x1dc8ce0, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(header, 0xb0, 32, read_1, operation_failure, 0x1dc7af0)) {
                    return false;
                }
                if (!read_feature_data_array(ctx, read_1, operation_failure)) {
                    return false;
                }

                if (!signed_list(ctx, header, 0x88, 0x148, 32, 0x1dc7af0, ai_group, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!ctx.subview(header, 0xd0, 32, read_2, operation_failure, 0x1dc7af0)) {
                    return false;
                }
                if (!ai_group(ctx, read_2, operation_failure)) {
                    return false;
                }

                if (!signed_list(ctx, header, 0x90, 0x14c, 8, 0x1dc7af0, {}, operation_failure)) {
                    return false;
                }
                if (!signed_list(ctx, header, 0x98, 0x150, 32, 0x1dc7af0, ai_script_group, operation_failure)) {
                    return false;
                }

                if (!signed_list(ctx, header, 0xf0, 0x154, 8, 0x1dc7af0, metabone_pointer, operation_failure)) {
                    return false;
                }

                for (const auto [slot, kind, rva] : {
                         std::tuple{0xa0, 110, 0x1dc3710},
                         std::tuple{0xa8, 145, 0x1dc92a0},
                         std::tuple{0x170, 14, 0x1dc1680},
                         std::tuple{0x178, 14, 0x1dc1680},
                     }) {
                    if (!ctx.asset_pointer(header, slot, kind, rva, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool character(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!ctx.asset_pointer(header, 0x38, 213, 0x1dc8a00, operation_failure)) {
                    return false;
                }

                if (!counted(ctx, header, 0x48, 0x40, 16, false, 0x1dfb6a0, operation_failure, dismemberment_pair)) {
                    return false;
                }

                for (std::size_t slot = 0x68; slot <= 0x84; slot += 4) {
                    if (!script(ctx, header, slot, operation_failure)) {
                        return false;
                    }
                }
                if (!signed_list(ctx, header, 0x58, 0x50, 8, 0x1dfb6a0, ai_settings, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(header, 0x60, 375, 0x1dfbb80, operation_failure)) {
                    return false;
                }

                if (!script(ctx, header, 0x88, operation_failure)) {
                    return false;
                }

                if (!signed_list(ctx, header, 0x90, 0x8c, 8, 0x1dfbe50, character_string, operation_failure)) {
                    return false;
                }

                if (!script(ctx, header, 0xbc, operation_failure)) {
                    return false;
                }

                if (!deferred_array(ctx,
                        header,
                        0xc8,
                        true,
                        0x1dfb6a0,
                        [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::int32_t read_1;
                    if (!ctx.field<std::int32_t>(header, 0xc0, read_1, operation_failure, 0x1dfb6a0)) {
                        return false;
                    }
                    operation_output = ExtentValue{static_cast<std::size_t>(std::int64_t(read_1)), 24};
                    return true;
                },
                        character_variant,
                        operation_failure)) {
                    return false;
                }
                for (const auto slot : {0xd0, 0xd8, 0xe0}) {
                    if (!ctx.asset_pointer(header, slot, 62, 0x1dfbfd0, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool character_pointer(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(row, 0, 61, 0x1dfb440, operation_failure);
        }
        bool character_string(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return text(ctx, row, 0, 0x1dfbe50, operation_failure);
        }
        bool character_variant(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return deferred_array(ctx,
                row,
                0x10,
                true,
                0x1dfb1a0,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t read_1;
                if (!ctx.field<std::int32_t>(row, 0xc, read_1, operation_failure, 0x1dfb1a0)) {
                    return false;
                }
                operation_output = ExtentValue{static_cast<std::size_t>(std::int64_t(read_1)), 32};
                return true;
            },
                character_variant_value,
                operation_failure);
        }
        bool character_variant_value(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return script(ctx, row, 8, operation_failure);
        }
        bool dismemberment(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!counted(ctx, header, 8, 0x18, 16, true, 0x1e12790, operation_failure, dismemberment_group)) {
                    return false;
                }

                return counted(ctx, header, 0x10, 0x1c, 32, true, 0x1e12790, operation_failure, {});
            }, operation_failure);
        }
        bool dismemberment_group(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return counted(ctx, row, 0, 8, 56, true, 0x1e12bd0, operation_failure, dismemberment_materials);
        }
        bool dismemberment_materials(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(row, 0x28, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(row, 0x30, 58, 0x1df1a50, operation_failure);
        }
        bool dismemberment_pair(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(row, 0, 325, 0x1e11ad0, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(row, 8, 325, 0x1e11ad0, operation_failure);
        }
        bool gameprops(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                for (const auto slot : {0x10, 0x20}) {
                    if (!ctx.asset_pointer(header, slot, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                if (!text(ctx, header, 0x58, 0x1e26f10, operation_failure)) {
                    return false;
                }

                for (const auto slot : {0x250, 0x258}) {
                    if (!ctx.asset_pointer(header, slot, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool impact_effects(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            const bool expanded = row.size == 72;
            for (std::size_t slot = 0; slot <= (expanded ? 0x38u : 0x28u); slot += 8) {
                if (!ctx.asset_pointer(row, slot, 58, expanded ? 0x1e5afe0 : 0x1df1a50, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool metabone_byte(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return deferred_array(ctx,
                row,
                0,
                false,
                0x1e714b0,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 1};
                return true;
            },
                {},
                operation_failure);
        }
        /** @brief 解释原生16B选择记录的00选择字节与08外置载荷，不推测标量业务含义。 */
        bool metabone_selector(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            std::uint8_t selector;
            if (!ctx.field<std::uint8_t>(row, 0, selector, operation_failure, 0x1cf36b0)) {
                return false;
            }
            if (selector > 2) {
                return true;
            }
            std::optional<View> payload;
            return reference_array(
                ctx, row, 8, 1, 12 - 4 * selector, false, 0x1cf36b0, {}, false, payload, operation_failure);
        }
        bool metabone_byte_group(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            const bool selectors = ctx.alternative(WireLayout::metabone_selectors);
            return counted(ctx,
                row,
                0x18,
                0x10,
                selectors ? 16 : 8,
                false,
                0x1e71600,
                operation_failure,
                selectors ? metabone_selector : metabone_byte);
        }
        bool metabone_group(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count, stride] :
                {std::tuple{0x18, 0x14, 24}, std::tuple{0x28, 0x20, 12}, std::tuple{0x38, 0x30, 16}}) {
                if (!counted(ctx, row, slot, count, stride, false, 0x1e71700, operation_failure, {})) {
                    return false;
                }
            }
            const bool selectors = ctx.alternative(WireLayout::metabone_selectors);
            if (!counted(ctx,
                    row,
                    0x48,
                    0x40,
                    selectors ? 16 : 8,
                    false,
                    0x1e71700,
                    operation_failure,
                    selectors ? metabone_selector : metabone_byte)) {
                return false;
            }

            return counted(ctx, row, 0x58, 0x50, 32, false, 0x1e71700, operation_failure, metabone_byte_group);
        }
        bool metabone_pointer(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(row, 0, 401, 0x1e70f10, operation_failure);
        }
        bool metabones(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            const bool selectors = ctx.alternative(WireLayout::metabone_selectors);
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                // 当前48B根只读取28/count20，08..1F无脚本字符串消费。
                if (!selectors && !script(ctx, header, 0x10, operation_failure)) {
                    return false;
                }

                return counted(ctx, header, 0x28, 0x20, 96, false, 0x1e71170, operation_failure, metabone_group);
            }, operation_failure);
        }
        bool script_row(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return script(ctx, row, 0, operation_failure);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
            bool (*body)(Context &, View, diagnostics::Failure &);
        };
        constexpr Layout layouts[] = {{60, 384, ai_type},
            {61, 232, character},
            {78, 624, gameprops},
            {197, 72, ai_impact},
            {213, 40, dismemberment},
            {401, 48, metabones}};
    } // namespace
    bool world_prerequisites_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_world_prerequisites(Context &c, diagnostics::Failure &operation_failure) {
        const auto it = std::ranges::find(layouts, c.kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message(
                    "message.world-prerequisites.world_prerequisite_reader_has_not_been_migrated"));
            return false;
        }
        const auto size = c.kind == 197 && c.alternative(WireLayout::ai_impact_table) ? 88 : it->size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (recurse) {
            if (!it->body(c, v, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
