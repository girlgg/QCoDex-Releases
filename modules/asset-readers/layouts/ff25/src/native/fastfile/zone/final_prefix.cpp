#include <qcodex/localization/message.hpp>
// Literal final provider inputs from the frozen IW FF25 load chain.
#include "zone.hpp"
#include "weapons.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        struct OwnedChild {
            View owner;
            bool (*body)(Context &, View, View, diagnostics::Failure &);
        };
        bool prefix_array(Context &c,
            View v,
            std::size_t at,
            std::size_t n,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            std::optional<OwnedChild> child = {}) {
            Child visit;
            if (child) {
                visit = [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return child->body(c, row, child->owner, operation_failure);
                };
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, n, stride, false, rva, visit, false, validation, operation_failure);
        }
        std::uint64_t mul64(std::uint64_t a, std::uint64_t b) {
            return a * b;
        }
        bool body_1dd76e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1df30e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1df56a0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e4c4f0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e4c810(Context &ctx, View object, View /*owner*/, diagnostics::Failure &operation_failure);
        bool body_1e4c950(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool body_1e4d1d0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_56(Context &ctx, View object, std::uint32_t rva, diagnostics::Failure &operation_failure);
        bool data(
            Context &ctx, View object, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure);
        bool material_351(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool row_1df5b30(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool row_1df5c70(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool row_1ea2a60(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool row_data_16(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure);
        bool body_1dd76e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(object, 8, read_1, operation_failure, 0x1DD76E0)) {
                return false;
            }
            if (read_1 != 0) {
                std::uint32_t count;
                if (!ctx.field<std::uint32_t>(object, 4, count, operation_failure, 0x1DD76E0)) {
                    return false;
                }
                if (!prefix_array(
                        ctx, object, 8, count, 48, 0x1DD76E0, operation_failure, OwnedChild{object, body_1e4c950})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1df30e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const auto rva = 0x1DF30E0;
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, 0x30, read_1, operation_failure, rva)) {
                    return false;
                }
                if (read_1 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x28, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x30, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_2;
                if (!ctx.field<std::uint64_t>(object, 0x40, read_2, operation_failure, rva)) {
                    return false;
                }
                if (read_2 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x38, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x40, count, 56, rva, operation_failure, OwnedChild{object, row_1df5b30})) {
                        return false;
                    }
                }

                std::uint64_t read_3;
                if (!ctx.field<std::uint64_t>(object, 0x50, read_3, operation_failure, rva)) {
                    return false;
                }
                if (read_3 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x48, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x50, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_4;
                if (!ctx.field<std::uint64_t>(object, 0x60, read_4, operation_failure, rva)) {
                    return false;
                }
                if (read_4 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x58, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x60, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_5;
                if (!ctx.field<std::uint64_t>(object, 0x78, read_5, operation_failure, rva)) {
                    return false;
                }
                if (read_5 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x70, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x78, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_6;
                if (!ctx.field<std::uint64_t>(object, 0x88, read_6, operation_failure, rva)) {
                    return false;
                }
                if (read_6 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x80, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x88, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_7;
                if (!ctx.field<std::uint64_t>(object, 0xa8, read_7, operation_failure, rva)) {
                    return false;
                }
                if (read_7 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0xa0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0xa8, mul64(count, 4), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_8;
                if (!ctx.field<std::uint64_t>(object, 0xb8, read_8, operation_failure, rva)) {
                    return false;
                }
                if (read_8 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0xb0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0xb8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_9;
                if (!ctx.field<std::uint64_t>(object, 0xc8, read_9, operation_failure, rva)) {
                    return false;
                }
                if (read_9 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0xc0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0xc8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_10;
                if (!ctx.field<std::uint64_t>(object, 0xe8, read_10, operation_failure, rva)) {
                    return false;
                }
                if (read_10 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0xe0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0xe8, mul64(count, 24), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_11;
                if (!ctx.field<std::uint64_t>(object, 0x108, read_11, operation_failure, rva)) {
                    return false;
                }
                if (read_11 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x100, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x108, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_12;
                if (!ctx.field<std::uint64_t>(object, 0x128, read_12, operation_failure, rva)) {
                    return false;
                }
                if (read_12 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x120, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x128, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_13;
                if (!ctx.subview(object, 0x158, 32, read_13, operation_failure, rva)) {
                    return false;
                }
                if (!body_1df56a0(ctx, read_13, operation_failure)) {
                    return false;
                }

                std::uint64_t read_14;
                if (!ctx.field<std::uint64_t>(object, 0x188, read_14, operation_failure, rva)) {
                    return false;
                }
                if (read_14 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x180, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x188, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_15;
                if (!ctx.field<std::uint64_t>(object, 0x198, read_15, operation_failure, rva)) {
                    return false;
                }
                if (read_15 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x190, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x198, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_16;
                if (!ctx.field<std::uint64_t>(object, 0x1a8, read_16, operation_failure, rva)) {
                    return false;
                }
                if (read_16 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x1a0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x1a8, count, 56, rva, operation_failure, OwnedChild{object, row_1df5c70})) {
                        return false;
                    }
                }

                std::uint64_t read_17;
                if (!ctx.field<std::uint64_t>(object, 0x1b8, read_17, operation_failure, rva)) {
                    return false;
                }
                if (read_17 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x1b0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x1b8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_18;
                if (!ctx.field<std::uint64_t>(object, 0x1c8, read_18, operation_failure, rva)) {
                    return false;
                }
                if (read_18 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x1c0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x1c8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_19;
                if (!ctx.field<std::uint64_t>(object, 0x1e0, read_19, operation_failure, rva)) {
                    return false;
                }
                if (read_19 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x1d8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x1e0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_20;
                if (!ctx.field<std::uint64_t>(object, 0x200, read_20, operation_failure, rva)) {
                    return false;
                }
                if (read_20 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x1f8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x200, mul64(count, 16), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_21;
                if (!ctx.field<std::uint64_t>(object, 0x218, read_21, operation_failure, rva)) {
                    return false;
                }
                if (read_21 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x210, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x218, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_22;
                if (!ctx.field<std::uint64_t>(object, 0x230, read_22, operation_failure, rva)) {
                    return false;
                }
                if (read_22 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x228, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x230, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_23;
                if (!ctx.field<std::uint64_t>(object, 0x248, read_23, operation_failure, rva)) {
                    return false;
                }
                if (read_23 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x240, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x248, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_24;
                if (!ctx.field<std::uint64_t>(object, 0x258, read_24, operation_failure, rva)) {
                    return false;
                }
                if (read_24 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x250, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x258, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_25;
                if (!ctx.field<std::uint64_t>(object, 0x268, read_25, operation_failure, rva)) {
                    return false;
                }
                if (read_25 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x260, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x268, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_26;
                if (!ctx.field<std::uint64_t>(object, 0x290, read_26, operation_failure, rva)) {
                    return false;
                }
                if (read_26 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x288, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x290, mul64(count, 16), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_27;
                if (!ctx.field<std::uint64_t>(object, 0x2a0, read_27, operation_failure, rva)) {
                    return false;
                }
                if (read_27 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x298, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2a0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_28;
                if (!ctx.field<std::uint64_t>(object, 0x2b0, read_28, operation_failure, rva)) {
                    return false;
                }
                if (read_28 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2a8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2b0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_29;
                if (!ctx.field<std::uint64_t>(object, 0x2c0, read_29, operation_failure, rva)) {
                    return false;
                }
                if (read_29 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2b8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2c0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_30;
                if (!ctx.field<std::uint64_t>(object, 0x2d0, read_30, operation_failure, rva)) {
                    return false;
                }
                if (read_30 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2c8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2d0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_31;
                if (!ctx.field<std::uint64_t>(object, 0x2e0, read_31, operation_failure, rva)) {
                    return false;
                }
                if (read_31 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2d8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2e0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_32;
                if (!ctx.field<std::uint64_t>(object, 0x2f0, read_32, operation_failure, rva)) {
                    return false;
                }
                if (read_32 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2e8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x2f0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_33;
                if (!ctx.field<std::uint64_t>(object, 0x300, read_33, operation_failure, rva)) {
                    return false;
                }
                if (read_33 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x2f8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x300, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_34;
                if (!ctx.field<std::uint64_t>(object, 0x310, read_34, operation_failure, rva)) {
                    return false;
                }
                if (read_34 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x308, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x310, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_35;
                if (!ctx.field<std::uint64_t>(object, 0x320, read_35, operation_failure, rva)) {
                    return false;
                }
                if (read_35 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x318, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x320, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_36;
                if (!ctx.field<std::uint64_t>(object, 0x330, read_36, operation_failure, rva)) {
                    return false;
                }
                if (read_36 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x328, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x330, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_37;
                if (!ctx.field<std::uint64_t>(object, 0x340, read_37, operation_failure, rva)) {
                    return false;
                }
                if (read_37 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x338, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x340, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_38;
                if (!ctx.field<std::uint64_t>(object, 0x350, read_38, operation_failure, rva)) {
                    return false;
                }
                if (read_38 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x348, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x350, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_39;
                if (!ctx.field<std::uint64_t>(object, 0x360, read_39, operation_failure, rva)) {
                    return false;
                }
                if (read_39 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x358, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x360, mul64(count, 4), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_40;
                if (!ctx.field<std::uint64_t>(object, 0x380, read_40, operation_failure, rva)) {
                    return false;
                }
                if (read_40 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x378, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x380, mul64(count, 16), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_41;
                if (!ctx.field<std::uint64_t>(object, 0x3a8, read_41, operation_failure, rva)) {
                    return false;
                }
                if (read_41 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3a0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x3a8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_42;
                if (!ctx.field<std::uint64_t>(object, 0x3b8, read_42, operation_failure, rva)) {
                    return false;
                }
                if (read_42 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3b0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x3b8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_43;
                if (!ctx.field<std::uint64_t>(object, 0x3c8, read_43, operation_failure, rva)) {
                    return false;
                }
                if (read_43 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3c0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x3c8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_44;
                if (!ctx.field<std::uint64_t>(object, 0x3d8, read_44, operation_failure, rva)) {
                    return false;
                }
                if (read_44 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3d0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x3d8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_45;
                if (!ctx.field<std::uint64_t>(object, 0x3e8, read_45, operation_failure, rva)) {
                    return false;
                }
                if (read_45 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3e0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x3e8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_46;
                if (!ctx.field<std::uint64_t>(object, 0x400, read_46, operation_failure, rva)) {
                    return false;
                }
                if (read_46 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x3f8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x400, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_47;
                if (!ctx.field<std::uint64_t>(object, 0x468, read_47, operation_failure, rva)) {
                    return false;
                }
                if (read_47 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x460, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x468, mul64(count, 12), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_48;
                if (!ctx.field<std::uint64_t>(object, 0x478, read_48, operation_failure, rva)) {
                    return false;
                }
                if (read_48 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x470, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x478, mul64(count, 20), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_49;
                if (!ctx.field<std::uint64_t>(object, 0x498, read_49, operation_failure, rva)) {
                    return false;
                }
                if (read_49 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x490, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x498, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_50;
                if (!ctx.field<std::uint64_t>(object, 0x4a8, read_50, operation_failure, rva)) {
                    return false;
                }
                if (read_50 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x4a0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x4a8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_51;
                if (!ctx.field<std::uint64_t>(object, 0x4b8, read_51, operation_failure, rva)) {
                    return false;
                }
                if (read_51 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x4b0, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x4b8, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_52;
                if (!ctx.field<std::uint64_t>(object, 0x598, read_52, operation_failure, rva)) {
                    return false;
                }
                if (read_52 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x590, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x598, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_53;
                if (!ctx.field<std::uint64_t>(object, 0x5b0, read_53, operation_failure, rva)) {
                    return false;
                }
                if (read_53 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x5a8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x5b0, count, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }

                std::uint64_t read_54;
                if (!ctx.field<std::uint64_t>(object, 0x618, read_54, operation_failure, rva)) {
                    return false;
                }
                if (read_54 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x610, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x618, mul64(count, 16), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_55;
                if (!ctx.field<std::uint64_t>(object, 0x630, read_55, operation_failure, rva)) {
                    return false;
                }
                if (read_55 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x628, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x630, mul64(count, 8), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_56;
                if (!ctx.subview(object, 0x668, 16, read_56, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_56, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_57;
                if (!ctx.subview(object, 0x678, 16, read_57, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_57, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_58;
                if (!ctx.subview(object, 0x688, 16, read_58, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_58, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_59;
                if (!ctx.subview(object, 0x6d0, 16, read_59, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_59, operation_failure)) {
                    return false;
                }

                std::uint64_t read_60;
                if (!ctx.field<std::uint64_t>(object, 0x788, read_60, operation_failure, rva)) {
                    return false;
                }
                if (read_60 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 0x780, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x788, mul64(count, 4), 1, rva, operation_failure, {})) {
                        return false;
                    }
                }

                return data(ctx, object, 0x790, rva, operation_failure);
            }, operation_failure);
        }
        bool body_1df56a0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at] : {std::pair{8, 0}, std::pair{0x18, 0x10}}) {
                std::uint64_t read_2;
                if (!ctx.field<std::uint64_t>(object, slot, read_2, operation_failure, 0x1DF56A0)) {
                    return false;
                }
                if (read_2 != 0) {
                    std::uint64_t read_1;
                    if (!ctx.field<std::uint64_t>(object, count_at, read_1, operation_failure, 0x1DF56A0)) {
                        return false;
                    }
                    const auto count = mul64(read_1, 16);
                    if (!prefix_array(ctx, object, slot, count, 1, 0x1DF56A0, operation_failure, {})) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool body_1e4c4f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const auto rva = 0x1E4C4F0;
                if (!data(ctx, object, 8, rva, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(object, 0x40, 16, read_1, operation_failure, rva)) {
                    return false;
                }
                if (!body_1dd76e0(ctx, read_1, operation_failure)) {
                    return false;
                }

                std::uint64_t read_2;
                if (!ctx.field<std::uint64_t>(object, 0x58, read_2, operation_failure, rva)) {
                    return false;
                }
                if (read_2 != 0) {
                    std::uint32_t count;
                    if (!ctx.field<std::uint32_t>(object, 0x50, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(ctx, object, 0x58, count, 8, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::uint64_t read_3;
                if (!ctx.field<std::uint64_t>(object, 0x68, read_3, operation_failure, rva)) {
                    return false;
                }
                if (read_3 != 0) {
                    std::uint32_t count;
                    if (!ctx.field<std::uint32_t>(object, 0x60, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x68, count, 24, rva, operation_failure, OwnedChild{object, body_1e4c810})) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool body_1e4c810(Context &ctx, View object, View /*owner*/, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(object, 0x10, read_1, operation_failure, 0x1E4C810)) {
                return false;
            }
            if (read_1 != 0) {
                std::uint32_t count;
                if (!ctx.field<std::uint32_t>(object, 0xC, count, operation_failure, 0x1E4C810)) {
                    return false;
                }
                if (!prefix_array(
                        ctx, object, 0x10, count, 48, 0x1E4C810, operation_failure, OwnedChild{object, body_1e4c950})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e4c950(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at] : {std::pair{0x18, 0x14}, std::pair{0x28, 0x20}}) {
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(row, slot, read_1, operation_failure, 0x1E4C950)) {
                    return false;
                }
                if (read_1 != 0) {
                    std::uint32_t count;
                    if (!ctx.field<std::uint32_t>(row, count_at, count, operation_failure, 0x1E4C950)) {
                        return false;
                    }
                    if (!prefix_array(ctx, row, slot, count, 8, 0x1E4C950, operation_failure, {})) {
                        return false;
                    }
                }
            }

            return true;
        }
        bool body_1e4d1d0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const auto rva = 0x1E4D1D0;
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, 0x10, read_1, operation_failure, rva)) {
                    return false;
                }
                if (read_1 != 0) {
                    std::uint64_t count;
                    if (!ctx.field<std::uint64_t>(object, 8, count, operation_failure, rva)) {
                        return false;
                    }
                    if (!prefix_array(
                            ctx, object, 0x10, count, 32, rva, operation_failure, OwnedChild{object, material_351})) {
                        return false;
                    }
                }

                if (!ctx.asset_pointer(object, 0x28, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(object, 0x30, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }

                return data(ctx, object, 0x40, rva, operation_failure);
            }, operation_failure);
        }
        bool body_56(Context &ctx, View object, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(object, 0x10, read_1, operation_failure, rva)) {
                return false;
            }
            if (read_1 != 0) {
                std::uint64_t count;
                if (!ctx.field<std::uint64_t>(object, 8, count, operation_failure, rva)) {
                    return false;
                }
                if (!prefix_array(
                        ctx, object, 0x10, count, 48, rva, operation_failure, OwnedChild{object, row_data_16})) {
                    return false;
                }
            }

            return data(ctx, object, 0x18, rva, operation_failure);
        }
        bool data(
            Context &ctx, View object, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, at, 32, read_1, operation_failure, rva)) {
                return false;
            }
            return read_feature_data_array(ctx, read_1, operation_failure);
        }
        bool material_351(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(row, 0x18, 14, 0x1DC1680, operation_failure);
        }
        bool row_1df5b30(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return body_56(ctx, row, 0x1DF5B30, operation_failure);
        }
        bool row_1df5c70(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return body_56(ctx, row, 0x1DF5C70, operation_failure);
        }
        bool row_1ea2a60(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return data(ctx, row, 8, 0x1DF30E0, operation_failure);
        }
        bool row_data_16(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return data(ctx, row, 0x10, 0x1DF5B30, operation_failure);
        }
        bool expanded_constants(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                constexpr auto rva = 0x1e5c7c0;
                const auto word = [&](std::size_t at,
                                      std::size_t &operation_output,
                                      diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_1;
                    if (!c.field<std::uint64_t>(object, at, read_1, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = read_1;
                    return true;
                };
                std::size_t read_2;
                if (!word(0x30, read_2, operation_failure)) {
                    return false;
                }

                if (read_2) {
                    std::size_t read_1;
                    if (!word(0x28, read_1, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x30, read_1, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_4;
                if (!word(0x40, read_4, operation_failure)) {
                    return false;
                }

                if (read_4) {
                    std::size_t read_3;
                    if (!word(0x38, read_3, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x40, read_3, 56, rva, operation_failure, OwnedChild{object, row_1df5b30})) {
                        return false;
                    }
                }
                std::size_t read_6;
                if (!word(0x50, read_6, operation_failure)) {
                    return false;
                }

                if (read_6) {
                    std::size_t read_5;
                    if (!word(0x48, read_5, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x50, read_5, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_8;
                if (!word(0x60, read_8, operation_failure)) {
                    return false;
                }

                if (read_8) {
                    std::size_t read_7;
                    if (!word(0x58, read_7, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x60, read_7, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_10;
                if (!word(0x78, read_10, operation_failure)) {
                    return false;
                }

                if (read_10) {
                    std::size_t read_9;
                    if (!word(0x70, read_9, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x78, read_9, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_12;
                if (!word(0x88, read_12, operation_failure)) {
                    return false;
                }

                if (read_12) {
                    std::size_t read_11;
                    if (!word(0x80, read_11, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x88, read_11, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_14;
                if (!word(0xa8, read_14, operation_failure)) {
                    return false;
                }

                if (read_14) {
                    std::size_t read_13;
                    if (!word(0xa0, read_13, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0xa8, read_13, 4, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_16;
                if (!word(0xb8, read_16, operation_failure)) {
                    return false;
                }

                if (read_16) {
                    std::size_t read_15;
                    if (!word(0xb0, read_15, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0xb8, read_15, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_18;
                if (!word(0xc8, read_18, operation_failure)) {
                    return false;
                }

                if (read_18) {
                    std::size_t read_17;
                    if (!word(0xc0, read_17, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0xc8, read_17, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_20;
                if (!word(0xe8, read_20, operation_failure)) {
                    return false;
                }

                if (read_20) {
                    std::size_t read_19;
                    if (!word(0xe0, read_19, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0xe8, read_19, 24, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t first_raw_pointer;
                if (!word(0x100, first_raw_pointer, operation_failure)) {
                    return false;
                }

                if (first_raw_pointer) {
                    std::size_t read_21;
                    if (!word(0xf8, read_21, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x100, read_21, 4, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::size_t second_raw_pointer;
                if (!word(0x120, second_raw_pointer, operation_failure)) {
                    return false;
                }

                if (second_raw_pointer) {
                    std::size_t read_22;
                    if (!word(0x118, read_22, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x120, read_22, 8, rva, operation_failure, {})) {
                        return false;
                    }
                }

                std::size_t read_24;
                if (!word(0x140, read_24, operation_failure)) {
                    return false;
                }

                if (read_24) {
                    std::size_t read_23;
                    if (!word(0x138, read_23, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x140, read_23, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_26;
                if (!word(0x158, read_26, operation_failure)) {
                    return false;
                }

                if (read_26) {
                    std::size_t read_25;
                    if (!word(0x150, read_25, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x158, read_25, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_28;
                if (!word(0x178, read_28, operation_failure)) {
                    return false;
                }

                if (read_28) {
                    std::size_t read_27;
                    if (!word(0x170, read_27, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x178, read_27, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_29;
                if (!c.subview(object, 0x1a8, 32, read_29, operation_failure, rva)) {
                    return false;
                }
                if (!body_1df56a0(c, read_29, operation_failure)) {
                    return false;
                }

                std::size_t read_31;
                if (!word(0x1d0, read_31, operation_failure)) {
                    return false;
                }

                if (read_31) {
                    std::size_t read_30;
                    if (!word(0x1c8, read_30, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x1d0, read_30, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_33;
                if (!word(0x1e8, read_33, operation_failure)) {
                    return false;
                }

                if (read_33) {
                    std::size_t read_32;
                    if (!word(0x1e0, read_32, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x1e8, read_32, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_35;
                if (!word(0x1f8, read_35, operation_failure)) {
                    return false;
                }

                if (read_35) {
                    std::size_t read_34;
                    if (!word(0x1f0, read_34, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x1f8, read_34, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_37;
                if (!word(0x208, read_37, operation_failure)) {
                    return false;
                }

                if (read_37) {
                    std::size_t read_36;
                    if (!word(0x200, read_36, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x208, read_36, 56, rva, operation_failure, OwnedChild{object, row_1df5b30})) {
                        return false;
                    }
                }
                std::size_t read_39;
                if (!word(0x218, read_39, operation_failure)) {
                    return false;
                }

                if (read_39) {
                    std::size_t read_38;
                    if (!word(0x210, read_38, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x218, read_38, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_41;
                if (!word(0x228, read_41, operation_failure)) {
                    return false;
                }

                if (read_41) {
                    std::size_t read_40;
                    if (!word(0x220, read_40, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x228, read_40, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_43;
                if (!word(0x240, read_43, operation_failure)) {
                    return false;
                }

                if (read_43) {
                    std::size_t read_42;
                    if (!word(0x238, read_42, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x240, read_42, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_45;
                if (!word(0x260, read_45, operation_failure)) {
                    return false;
                }

                if (read_45) {
                    std::size_t read_44;
                    if (!word(0x258, read_44, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x260, read_44, 16, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_47;
                if (!word(0x278, read_47, operation_failure)) {
                    return false;
                }

                if (read_47) {
                    std::size_t read_46;
                    if (!word(0x270, read_46, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x278, read_46, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_49;
                if (!word(0x290, read_49, operation_failure)) {
                    return false;
                }

                if (read_49) {
                    std::size_t read_48;
                    if (!word(0x288, read_48, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x290, read_48, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_51;
                if (!word(0x2a8, read_51, operation_failure)) {
                    return false;
                }

                if (read_51) {
                    std::size_t read_50;
                    if (!word(0x2a0, read_50, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x2a8, read_50, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_53;
                if (!word(0x2b8, read_53, operation_failure)) {
                    return false;
                }

                if (read_53) {
                    std::size_t read_52;
                    if (!word(0x2b0, read_52, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x2b8, read_52, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_55;
                if (!word(0x2c8, read_55, operation_failure)) {
                    return false;
                }

                if (read_55) {
                    std::size_t read_54;
                    if (!word(0x2c0, read_54, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x2c8, read_54, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_57;
                if (!word(0x2f8, read_57, operation_failure)) {
                    return false;
                }

                if (read_57) {
                    std::size_t read_56;
                    if (!word(0x2f0, read_56, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x2f8, read_56, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_59;
                if (!word(0x328, read_59, operation_failure)) {
                    return false;
                }

                if (read_59) {
                    std::size_t read_58;
                    if (!word(0x320, read_58, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x328, read_58, 16, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_61;
                if (!word(0x338, read_61, operation_failure)) {
                    return false;
                }

                if (read_61) {
                    std::size_t read_60;
                    if (!word(0x330, read_60, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x338, read_60, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_63;
                if (!word(0x348, read_63, operation_failure)) {
                    return false;
                }

                if (read_63) {
                    std::size_t read_62;
                    if (!word(0x340, read_62, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x348, read_62, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_65;
                if (!word(0x358, read_65, operation_failure)) {
                    return false;
                }

                if (read_65) {
                    std::size_t read_64;
                    if (!word(0x350, read_64, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x358, read_64, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_67;
                if (!word(0x368, read_67, operation_failure)) {
                    return false;
                }

                if (read_67) {
                    std::size_t read_66;
                    if (!word(0x360, read_66, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x368, read_66, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_69;
                if (!word(0x378, read_69, operation_failure)) {
                    return false;
                }

                if (read_69) {
                    std::size_t read_68;
                    if (!word(0x370, read_68, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x378, read_68, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_71;
                if (!word(0x388, read_71, operation_failure)) {
                    return false;
                }

                if (read_71) {
                    std::size_t read_70;
                    if (!word(0x380, read_70, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x388, read_70, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_73;
                if (!word(0x398, read_73, operation_failure)) {
                    return false;
                }

                if (read_73) {
                    std::size_t read_72;
                    if (!word(0x390, read_72, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x398, read_72, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_75;
                if (!word(0x3a8, read_75, operation_failure)) {
                    return false;
                }

                if (read_75) {
                    std::size_t read_74;
                    if (!word(0x3a0, read_74, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x3a8, read_74, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_77;
                if (!word(0x3b8, read_77, operation_failure)) {
                    return false;
                }

                if (read_77) {
                    std::size_t read_76;
                    if (!word(0x3b0, read_76, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x3b8, read_76, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_79;
                if (!word(0x3c8, read_79, operation_failure)) {
                    return false;
                }

                if (read_79) {
                    std::size_t read_78;
                    if (!word(0x3c0, read_78, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x3c8, read_78, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_81;
                if (!word(0x3d8, read_81, operation_failure)) {
                    return false;
                }

                if (read_81) {
                    std::size_t read_80;
                    if (!word(0x3d0, read_80, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x3d8, read_80, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_83;
                if (!word(0x3e8, read_83, operation_failure)) {
                    return false;
                }

                if (read_83) {
                    std::size_t read_82;
                    if (!word(0x3e0, read_82, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x3e8, read_82, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_85;
                if (!word(0x3f8, read_85, operation_failure)) {
                    return false;
                }

                if (read_85) {
                    std::size_t read_84;
                    if (!word(0x3f0, read_84, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x3f8, read_84, 4, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_87;
                if (!word(0x430, read_87, operation_failure)) {
                    return false;
                }

                if (read_87) {
                    std::size_t read_86;
                    if (!word(0x428, read_86, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x430, read_86, 16, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_89;
                if (!word(0x458, read_89, operation_failure)) {
                    return false;
                }

                if (read_89) {
                    std::size_t read_88;
                    if (!word(0x450, read_88, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x458, read_88, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_91;
                if (!word(0x468, read_91, operation_failure)) {
                    return false;
                }

                if (read_91) {
                    std::size_t read_90;
                    if (!word(0x460, read_90, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x468, read_90, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_93;
                if (!word(0x478, read_93, operation_failure)) {
                    return false;
                }

                if (read_93) {
                    std::size_t read_92;
                    if (!word(0x470, read_92, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x478, read_92, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_95;
                if (!word(0x488, read_95, operation_failure)) {
                    return false;
                }

                if (read_95) {
                    std::size_t read_94;
                    if (!word(0x480, read_94, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x488, read_94, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_97;
                if (!word(0x498, read_97, operation_failure)) {
                    return false;
                }

                if (read_97) {
                    std::size_t read_96;
                    if (!word(0x490, read_96, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x498, read_96, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_99;
                if (!word(0x4b0, read_99, operation_failure)) {
                    return false;
                }

                if (read_99) {
                    std::size_t read_98;
                    if (!word(0x4a8, read_98, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x4b0, read_98, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_101;
                if (!word(0x518, read_101, operation_failure)) {
                    return false;
                }

                if (read_101) {
                    std::size_t read_100;
                    if (!word(0x510, read_100, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x518, read_100, 12, rva, operation_failure, {})) {
                        return false;
                    }
                }
                std::size_t read_103;
                if (!word(0x538, read_103, operation_failure)) {
                    return false;
                }

                if (read_103) {
                    std::size_t read_102;
                    if (!word(0x530, read_102, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x538, read_102, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_105;
                if (!word(0x548, read_105, operation_failure)) {
                    return false;
                }

                if (read_105) {
                    std::size_t read_104;
                    if (!word(0x540, read_104, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x548, read_104, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_107;
                if (!word(0x558, read_107, operation_failure)) {
                    return false;
                }

                if (read_107) {
                    std::size_t read_106;
                    if (!word(0x550, read_106, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x558, read_106, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_109;
                if (!word(0x638, read_109, operation_failure)) {
                    return false;
                }

                if (read_109) {
                    std::size_t read_108;
                    if (!word(0x630, read_108, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x638, read_108, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_111;
                if (!word(0x6f0, read_111, operation_failure)) {
                    return false;
                }

                if (read_111) {
                    std::size_t read_110;
                    if (!word(0x6e8, read_110, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(
                            c, object, 0x6f0, read_110, 40, rva, operation_failure, OwnedChild{object, row_1ea2a60})) {
                        return false;
                    }
                }
                std::size_t read_113;
                if (!word(0x758, read_113, operation_failure)) {
                    return false;
                }

                if (read_113) {
                    std::size_t read_112;
                    if (!word(0x750, read_112, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x758, read_112, 8, rva, operation_failure, {})) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_114;
                if (!c.subview(object, 0x790, 16, read_114, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_114, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_115;
                if (!c.subview(object, 0x7a8, 16, read_115, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_115, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_116;
                if (!c.subview(object, 0x7b8, 16, read_116, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_116, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_117;
                if (!c.subview(object, 0x7c8, 16, read_117, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_117, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_118;
                if (!c.subview(object, 0x810, 16, read_118, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_118, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_119;
                if (!c.subview(object, 0x848, 16, read_119, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_119, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_120;
                if (!c.subview(object, 0x858, 16, read_120, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_120, operation_failure)) {
                    return false;
                }

                std::size_t read_122;
                if (!word(0x8e8, read_122, operation_failure)) {
                    return false;
                }

                if (read_122) {
                    std::size_t read_121;
                    if (!word(0x8e0, read_121, operation_failure)) {
                        return false;
                    }

                    if (!prefix_array(c, object, 0x8e8, read_121, 4, rva, operation_failure, {})) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_123;
                if (!c.subview(object, 0x970, 32, read_123, operation_failure, rva)) {
                    return false;
                }
                return read_feature_data_array(c, read_123, operation_failure);
            }, operation_failure);
        }
        bool row_sp_constants_56(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return body_56(ctx, row, 0x1d97080, operation_failure);
        }
        bool row_sp_constants_late_56(Context &ctx, View row, View /*owner*/, diagnostics::Failure &operation_failure) {
            return body_56(ctx, row, 0x1d971e0, operation_failure);
        }
        /** @brief 按 SP 原生 2304 字节根坐标顺序读取行为常量及其拥有的子项。 */
        bool sp_constants(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            // SP46199 1D943F0：56 个 owner 的独立原指令坐标；不是旧 MP 根的偏移投影。
            // 40B 行在 +8 预载 object32；两个 56B private 行保留各自入口和共同的实际字段语法。
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                constexpr auto rva = 0x1d943f0;
                struct Owner {
                    std::size_t count_at;
                    std::size_t stride;
                    bool (*body)(Context &, View, View, diagnostics::Failure &);
                };
                constexpr Owner owners[] = {
                    {0x28, 40, row_1ea2a60},
                    {0x38, 56, row_sp_constants_56},
                    {0x48, 40, row_1ea2a60},
                    {0x58, 40, row_1ea2a60},
                    {0x70, 40, row_1ea2a60},
                    {0x80, 40, row_1ea2a60},
                    {0xa0, 4, nullptr},
                    {0xb0, 40, row_1ea2a60},
                    {0xc0, 40, row_1ea2a60},
                    {0xe0, 24, nullptr},
                    {0xf8, 8, nullptr},
                    {0x118, 40, row_1ea2a60},
                    {0x138, 40, row_1ea2a60},
                    {0x190, 40, row_1ea2a60},
                    {0x1a8, 40, row_1ea2a60},
                    {0x1b8, 40, row_1ea2a60},
                    {0x1c8, 56, row_sp_constants_late_56},
                    {0x1d8, 40, row_1ea2a60},
                    {0x1e8, 40, row_1ea2a60},
                    {0x200, 40, row_1ea2a60},
                    {0x220, 16, nullptr},
                    {0x238, 40, row_1ea2a60},
                    {0x250, 40, row_1ea2a60},
                    {0x268, 40, row_1ea2a60},
                    {0x278, 40, row_1ea2a60},
                    {0x288, 40, row_1ea2a60},
                    {0x2b8, 40, row_1ea2a60},
                    {0x2e8, 16, nullptr},
                    {0x2f8, 40, row_1ea2a60},
                    {0x308, 40, row_1ea2a60},
                    {0x318, 40, row_1ea2a60},
                    {0x328, 40, row_1ea2a60},
                    {0x338, 40, row_1ea2a60},
                    {0x348, 40, row_1ea2a60},
                    {0x358, 40, row_1ea2a60},
                    {0x368, 40, row_1ea2a60},
                    {0x378, 40, row_1ea2a60},
                    {0x388, 40, row_1ea2a60},
                    {0x398, 40, row_1ea2a60},
                    {0x3a8, 40, row_1ea2a60},
                    {0x3b8, 4, nullptr},
                    {0x3f0, 16, nullptr},
                    {0x418, 40, row_1ea2a60},
                    {0x428, 40, row_1ea2a60},
                    {0x438, 40, row_1ea2a60},
                    {0x448, 40, row_1ea2a60},
                    {0x458, 40, row_1ea2a60},
                    {0x470, 40, row_1ea2a60},
                    {0x4d8, 12, nullptr},
                    {0x4f8, 40, row_1ea2a60},
                    {0x508, 40, row_1ea2a60},
                    {0x518, 40, row_1ea2a60},
                    {0x5f8, 40, row_1ea2a60},
                    {0x6b0, 40, row_1ea2a60},
                    {0x718, 8, nullptr},
                    {0x8a8, 4, nullptr},
                };
                for (const auto &owner : owners) {
                    // root170 的 private32 位于 count138 owner 与 count190 owner 之间。
                    if (owner.count_at == 0x190) {
                        View private_body;
                        if (!c.subview(object, 0x170, 32, private_body, operation_failure, rva)) {
                            return false;
                        }
                        if (!body_1df56a0(c, private_body, operation_failure)) {
                            return false;
                        }
                    }
                    // 七个 variant16 在 count718 owner 后、count8A8 owner 前处理。
                    if (owner.count_at == 0x8a8) {
                        for (const auto at : {0x758, 0x770, 0x780, 0x790, 0x7d8, 0x810, 0x820}) {
                            View variant;
                            if (!c.subview(object, at, 16, variant, operation_failure, rva)) {
                                return false;
                            }
                            if (!weapon::body_1df25e0(c, variant, operation_failure)) {
                                return false;
                            }
                        }
                    }
                    std::uint64_t present;
                    if (!c.field<std::uint64_t>(object, owner.count_at + 8, present, operation_failure, rva)) {
                        return false;
                    }
                    if (present != 0) {
                        std::uint64_t count;
                        if (!c.field<std::uint64_t>(object, owner.count_at, count, operation_failure, rva)) {
                            return false;
                        }
                        const auto child = owner.body ? std::optional{OwnedChild{object, owner.body}} : std::nullopt;
                        if (!prefix_array(
                                c, object, owner.count_at + 8, count, owner.stride, rva, operation_failure, child)) {
                            return false;
                        }
                    }
                }
                return data(c, object, 0x8e0, rva, operation_failure);
            }, operation_failure);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
            bool (*body)(Context &, View, diagnostics::Failure &);
        };
        constexpr Layout layouts[] = {{324, 1968, body_1df30e0}, {351, 96, body_1e4d1d0}, {371, 112, body_1e4c4f0}};
    } // namespace
    bool final_prefix_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_final_prefix(Context &c, diagnostics::Failure &operation_failure) {
        const auto it = std::ranges::find(layouts, c.kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.final-prefix.final_provider_reader_has_not_been_migrated"));
            return false;
        }
        const bool expanded = c.kind == 324 && c.alternative(WireLayout::behavior_constants);
        const bool compact = expanded && c.alternative(WireLayout::behavior_compact_body);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(compact ? 2304 : expanded ? 2448 : it->size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (recurse) {
            if (compact) {
                if (!sp_constants(c, v, operation_failure)) {
                    return false;
                }
            } else if (expanded) {
                if (!expanded_constants(c, v, operation_failure)) {
                    return false;
                }
            } else if (!it->body(c, v, operation_failure)) {
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
