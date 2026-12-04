// Literal xanimset field calls from the frozen variants load chain.
#include "animation.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation {
    bool water_1dc2e10(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::U32, 8, 0, 8, true, 0x1dc2e10, {}, operation_failure);
    }
    bool water_1dd65a0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::I32, 0, 8, 12, true, 0x1dd65a0, script_remap, operation_failure);
    }
    bool water_1dd6730(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!water_array(ctx, o, Width::U16, 0, 0x10, 32, true, 0x1dd6730, {}, operation_failure)) {
            return false;
        }

        return water_array(ctx, o, Width::U16, 8, 0x12, 16, true, 0x1dd6730, water_1dd65a0, operation_failure);
    }
    bool water_1dd6c90(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!water_array(ctx, o, Width::U32, 0, 0x10, 8, false, 0x1dd6c90, {}, operation_failure)) {
            return false;
        }

        return water_array(ctx, o, Width::U32, 8, 0x10, 4, false, 0x1dd6c90, script_remap, operation_failure);
    }
    bool water_1dd70e0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!ref_block(ctx, o, 0, 1, 16, false, 0x1dd70e0, operation_failure, water_1dc2e10)) {
            return false;
        }

        return ref_block(ctx, o, 8, 1, 0x88, false, 0x1dd70e0, operation_failure, water_1dd7240);
    }
    bool water_1dd7240(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        for (const auto [ptr, cnt] : {std::pair{8, 0}, std::pair{0x18, 0x10}, std::pair{0x28, 0x20}}) {
            if (!water_array(ctx, o, Width::I32, ptr, cnt, 16, true, 0x1dd7240, water_1e93d20, operation_failure)) {
                return false;
            }
        }
        for (const auto [ptr, cnt] :
            {std::pair{0x30, 0x60}, std::pair{0x38, 0x64}, std::pair{0x40, 0x68}, std::pair{0x48, 0x6c}}) {
            if (!water_array(ctx, o, Width::U32, ptr, cnt, 4, true, 0x1dd7240, {}, operation_failure)) {
                return false;
            }
        }
        if (!water_array(ctx, o, Width::U16, 0x50, 0x84, 4, true, 0x1dd7240, {}, operation_failure)) {
            return false;
        }

        if (!remap_at(ctx, o, 0x80, operation_failure)) {
            return false;
        }

        return asset_pointer(ctx, o, 0x58, 287, 0x1e94030, operation_failure);
    }
    bool water_1e93d20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::I32, 8, 4, 8, true, 0x1e93d20, {}, operation_failure);
    }
    bool water_1f1dff0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!water_array(ctx, o, Width::U16, 0x10, 0x2c, 24, false, 0x1f1dff0, {}, operation_failure)) {
                return false;
            }
            return water_array(ctx, o, Width::U8, 0x18, 0x2e, 16, false, 0x1f1dff0, water_union, operation_failure);
        }, operation_failure);
    }
    bool water_1f1e830(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::U32, 0, 8, 16, true, 0x1f1e830, water_1f1e6a0, operation_failure);
    }
    bool water_1f1eac0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::U32, 0, 8, 4, true, 0x1f1eac0, {}, operation_failure);
    }
    bool water_1f1ecd0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::U16, 0, 8, 16, true, 0x1f1ecd0, water_1f1eac0, operation_failure);
    }
    /// @brief 读取 MP 01DDC2B0 的 24 字节行表，供状态根和事件载荷共用。
    static bool read_xanim_state_rows(Context &ctx, View body, diagnostics::Failure &failure) {
        return water_array(ctx, body, Width::U8, 0, 8, 24, true, 0x1ddc2b0,
            [](Context &source, View row, diagnostics::Failure &issue) {
            return water_array(source, row, Width::U16, 0, 0x12, 16, true, 0x1ddc5d0, water_1f1eac0, issue) &&
                water_array(source, row, Width::U16, 8, 0x10, 2, true, 0x1ddc6e0, {}, issue);
        },
            failure);
    }
    /// @brief 读取 MP 01DE0867–01DE0940 的尾部引用及状态行表。
    static bool read_xanim_state_tail(Context &ctx, View root, diagnostics::Failure &failure) {
        return ref_block(ctx, root, 0x28, 1, 24, false, 0x1ddfef0, failure, water_1dd6c90) &&
            ref_block(ctx, root, 0x30, 1, 16, true, 0x1de0990, failure, water_1f21eb0) &&
            embedded(ctx, root, 0x38, 16, 0x1ddc2b0, read_xanim_state_rows, failure);
    }
    bool read_xanim_expanded_event_rows(Context &ctx, View body, diagnostics::Failure &failure) {
        return water_array(ctx, body, Width::U32, 0, 8, 48, false, 0x1ddf000, water_1f21390, failure) &&
            embedded(ctx, body, 0x10, 16, 0x1ddc2b0, read_xanim_state_rows, failure);
    }
    bool read_xanim_expanded_event_config(Context &ctx, View body, diagnostics::Failure &failure) {
        for (std::size_t slot = 0; slot < 0x40; slot += 0x10) {
            if (!water_array(ctx, body, Width::U32, slot, slot + 8, 4, false, 0x1ddf5c0, {}, failure)) {
                return false;
            }
        }
        return asset_pointer(ctx, body, 0x40, 287, 0x1d480a0, failure) &&
            embedded(ctx, body, 0x48, 16, 0x1ddcc50, water_1f1e6a0, failure) &&
            remap_at(ctx, body, 0x58, failure);
    }
    bool water_1f1edd0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        const bool current = ctx.alternative(WireLayout::xanim_graph);
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!water_array(
                    ctx, o, Width::U16, 8, current ? 0x38 : 0x28, 8, false, 0x1f1edd0, asset267, operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::U16,
                    0x10,
                    current ? 0x3a : 0x2a,
                    48,
                    true,
                    0x1f1edd0,
                    water_1f1f7d0,
                    operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::U16,
                    0x18,
                    current ? 0x3c : 0x2c,
                    16,
                    false,
                    0x1f1edd0,
                    water_union,
                    operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::U16,
                    0x20,
                    current ? 0x38 : 0x28,
                    8,
                    false,
                    0x1f1edd0,
                    script_remap,
                    operation_failure)) {
                return false;
            }

            if (current) {
                if (!water_array(ctx,
                        o,
                        Width::U16,
                        0x28,
                        0x30,
                        16,
                        false,
                        0x1f99e40,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return water_array(c, row, Width::I32, 8, 0, 16, true, 0x1f9dee0, water_1e93d20, operation_failure);
                },
                        operation_failure)) {
                    return false;
                }

            } else if (!embedded(ctx, o, 0x48, 16, 0x1f1edd0, water_1dd70e0, operation_failure)) {
                return false;
            }
            if (!asset_pointer(ctx, o, 0x58, 267, 0x1f1f300, operation_failure)) {
                return false;
            }

            if (!ref_block(ctx, o, 0x60, 1, 40, true, 0x1f1edd0, operation_failure, water_1f1f560)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 0x68, 267, 0x1f1f300, operation_failure)) {
                return false;
            }

            if (!ref_block(ctx, o, 0x70, 1, 40, true, 0x1f1edd0, operation_failure, water_1f1f560)) {
                return false;
            }

            return remap_at(ctx, o, 0x78, operation_failure);
        }, operation_failure);
    }
    bool water_1f1f560(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!embedded(ctx, o, 0, 16, 0x1f1f560, water_1f1e830, operation_failure)) {
            return false;
        }

        if (!water_array(ctx, o, Width::U16, 0x10, 0x20, 48, true, 0x1f1f560, water_1f1f7d0, operation_failure)) {
            return false;
        }

        if (!water_array(ctx, o, Width::U16, 0x18, 0x22, 16, false, 0x1f1f560, water_union, operation_failure)) {
            return false;
        }

        return remap_at(ctx, o, 0x24, operation_failure);
    }
    bool water_1f1f7d0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!embedded(ctx, o, 0, 16, 0x1f1f7d0, water_1f1e830, operation_failure)) {
            return false;
        }

        if (!asset_pointer(ctx, o, 0x10, 269, 0x1f1f940, operation_failure)) {
            return false;
        }

        if (!asset_pointer(ctx, o, 0x18, 268, 0x1f1dd90, operation_failure)) {
            return false;
        }

        std::uint64_t read_1;
        if (!ctx.field<std::uint64_t>(o, 0x20, read_1, operation_failure, 0x1f9aa30)) {
            return false;
        }
        if (read_1) {
            // MP 01DDDC82 的计数位置与 136 字节根不绑定。
            const bool count_at_28 = ctx.alternative(WireLayout::xanim_graph) ||
                ctx.alternative(WireLayout::xanim_transition_count28);
            if (!water_array(ctx,
                    o,
                    Width::U8,
                    0x20,
                    count_at_28 ? 0x28 : 0x29,
                    16,
                    false,
                    0x1f1f7d0,
                    water_union,
                    operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool water_1f20a30(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!water_array(ctx, o, Width::U32, 8, 0x18, 8, true, 0x1f20a30, {}, operation_failure)) {
            return false;
        }

        return water_array(ctx, o, Width::U32, 0x10, 0x18, 24, true, 0x1f20a30, {}, operation_failure);
    }
    bool water_1f20bb0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!water_array(ctx, o, Width::U32, 0, 0x10, 0x30, false, 0x1f20bb0, water_1f21390, operation_failure)) {
            return false;
        }

        return water_array(ctx, o, Width::U8, 8, 0x14, 16, true, 0x1f20bb0, water_1f1ecd0, operation_failure);
    }
    bool water_1f20d60(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!water_array(ctx, o, Width::U32, 8, 0x18, 8, true, 0x1f20d60, {}, operation_failure)) {
            return false;
        }

        if (!water_array(ctx, o, Width::U32, 0x10, 0x18, 24, true, 0x1f20d60, {}, operation_failure)) {
            return false;
        }

        if (!water_array(ctx, o, Width::U32, 0x20, 0x18, 4, true, 0x1f20d60, script_remap, operation_failure)) {
            return false;
        }

        return ref_block(ctx, o, 0x28, 1, 24, false, 0x1f20d60, operation_failure, water_1dd6c90);
    }
    bool water_1f21390(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        if (!embedded(ctx, o, 0x10, 16, 0x1f21390, water_1f1e830, operation_failure)) {
            return false;
        }

        return water_array(ctx, o, Width::U16, 0x20, 0x2c, 24, false, 0x1f21390, {}, operation_failure);
    }
    bool water_1f9c4c0(Context &c, View v, diagnostics::Failure &operation_failure) {
        for (std::size_t n = 0; n < 4; ++n) {
            if (!water_array(c, v, Width::U32, n * 8, 0x30 + n * 4, 4, true, 0x1f9c4c0, {}, operation_failure)) {
                return false;
            }
        }
        if (!water_array(c, v, Width::U16, 0x20, 0x54, 4, true, 0x1f9c4c0, {}, operation_failure)) {
            return false;
        }

        if (!remap_at(c, v, 0x50, operation_failure)) {
            return false;
        }

        return asset_pointer(c, v, 0x28, 287, 0x1f06ae0, operation_failure);
    }
    bool water_1f21a20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        const bool current = o.size == 136;
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!remap_at(ctx, o, 8, operation_failure)) {
                return false;
            }

            if (!remap_at(ctx, o, 0xc, operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::U16,
                    0x10,
                    current ? 0x78 : 0x80,
                    40,
                    true,
                    0x1f21a20,
                    water_1f1f560,
                    operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::U16,
                    0x18,
                    current ? 0x7a : 0x82,
                    48,
                    true,
                    0x1f21a20,
                    water_1f1f7d0,
                    operation_failure)) {
                return false;
            }

            if (!water_array(ctx,
                    o,
                    Width::I32,
                    0x20,
                    current ? 0x7c : 0x84,
                    16,
                    true,
                    0x1f21a20,
                    water_union,
                    operation_failure)) {
                return false;
            }

            if (!current) {
                bool has_tail = false;
                for (const auto slot : {0x28, 0x30, 0x38, 0x40}) {
                    std::uint64_t value;
                    if (!ctx.field<std::uint64_t>(o, slot, value, operation_failure, 0x1de05b0)) {
                        return false;
                    }
                    has_tail |= value != 0;
                }
                if (has_tail && ctx.alternative(WireLayout::xanim_state_tail24)) {
                    return read_xanim_state_tail(ctx, o, operation_failure);
                }
                if (!ref_block(ctx, o, 0x28, 1, 24, true, 0x1f21a20, operation_failure, water_1dd6730)) {
                    return false;
                }
            }
            if (!ref_block(ctx, o, current ? 0x28 : 0x30, 1, 24, false, 0x1f21a20, operation_failure, water_1dd6c90)) {
                return false;
            }

            if (!ref_block(ctx, o, current ? 0x30 : 0x38, 1, 16, true, 0x1f21a20, operation_failure, water_1f21eb0)) {
                return false;
            }

            return water_array(ctx,
                o,
                Width::U16,
                current ? 0x38 : 0x40,
                current ? 0x40 : 0x48,
                16,
                true,
                0x1f21a20,
                water_1f1ecd0,
                operation_failure);
        }, operation_failure);
    }
    bool water_1f21eb0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
        return water_array(ctx, o, Width::U32, 8, 0, 4, true, 0x1f21eb0, {}, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation

namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation {
    std::uint32_t event_rva(std::uint32_t tag) {
        constexpr std::uint32_t values[] = {0x1f14a20,
            0x1f15070,
            0x0,
            0x1f15450,
            0x1f15d00,
            0x1f16750,
            0x1f15e00,
            0x1f16230,
            0x1f16910,
            0x1f16bb0,
            0x1f16db0,
            0x1f16f70,
            0x1f17130,
            0x0,
            0x0,
            0x0,
            0x1f17780,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x1f18170,
            0x0,
            0x1f185b0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x1f18b40,
            0x1f18cc0,
            0x1f18fd0,
            0x0,
            0x1f191f0,
            0x0,
            0x0,
            0x1f197d0,
            0x1f195a0,
            0x1f19a00,
            0x1f19bd0,
            0x0,
            0x1f1a340,
            0x1f1a0f0,
            0x0,
            0x0,
            0x0,
            0x1f17c10,
            0x0,
            0x0,
            0x1f17540,
            0x0,
            0x1f19ef0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x0,
            0x1f183b0,
            0x0};
        return tag && tag <= std::size(values) ? values[tag - 1] : 0;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation
