// Ordered physical calls from the frozen IW FF25 weapons source.
#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    bool body_1efd650(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0x70, 0x1EFD650, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x478, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x448, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x450, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x458, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3f8, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x400, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x408, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3f0, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x378, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x388, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x380, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x390, 82, 0x1edba80, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x360, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x370, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x368, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3d0, 6, 0x1df0a90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3e0, 6, 0x1df0a90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3d8, 6, 0x1df0a90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3c8, 6, 0x1df0a90, operation_failure)) {
            return false;
        }

        if (!string(ctx, object, 0x78, 0x1EFD650, operation_failure)) {
            return false;
        }

        if (!string(ctx, object, 0x68, 0x1EFD650, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x88, 110, 0x1dc3710, operation_failure)) {
            return false;
        }

        if (!block(ctx, object, 0xa8, 16, 4, true, 0x1EFD650, operation_failure, remap_row)) {
            return false;
        }

        if (!block(ctx, object, 0xb0, 16, 4, true, 0x1EFD650, operation_failure, remap_row)) {
            return false;
        }

        if (!block(ctx, object, 0x140, 1, 128, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!block(ctx, object, 0x148, 16, 8, true, 0x1EFD650, operation_failure, asset_58)) {
            return false;
        }

        if (!block(ctx, object, 0x150, 1, 128, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xd0, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x120, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x130, 89, 0x1ee76d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3a8, 88, 0x1de5400, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x328, 177, 0x1eb30e0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xd8, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xe0, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xe8, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x418, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xf0, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xf8, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x100, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x108, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x110, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x118, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xc8, 145, 0x1dc92a0, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!ctx.subview(object, 0x6d0, 0x80, read_1, operation_failure, 0x1EFD650)) {
            return false;
        }
        if (!body_1dc1290(ctx, read_1, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x488, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x5b8, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x5c0, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x7f0, 6, 0x1df0a90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x410, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x158, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x160, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x168, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x170, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x178, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!block(ctx, object, 0x98, 1, 256, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!block(ctx, object, 0xa0, 1, 256, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x180, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x188, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x190, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x198, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1a0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1a8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1b0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1b8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x350, 124, 0x1dc8ce0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x358, 124, 0x1dc8ce0, operation_failure)) {
            return false;
        }

        if (!string(ctx, object, 0x80, 0x1EFD650, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
        if (!ctx.subview(object, 0x880, 0x10, read_2, operation_failure, 0x1EFD650)) {
            return false;
        }
        if (!body_1df25e0(ctx, read_2, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2f8, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x300, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x308, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x348, 138, 0x1ddfec0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x340, 138, 0x1ddfec0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x490, 68, 0x1dda930, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x498, 68, 0x1dda930, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x288, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x290, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x278, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x268, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x280, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x270, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1c0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x320, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x248, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x258, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x250, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x260, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x240, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1c8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x310, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x318, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3e8, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1e0, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1e8, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x200, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x208, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x210, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x218, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x220, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x228, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x230, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1f0, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1f8, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1d0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x1d8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2f0, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x90, 288, 0x1e11f10, operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0x60, 0xff0, Width::U32, 48, false, operation_failure, 0x1EFD650, body_1dd5de0)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x548, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x550, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x560, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x568, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x578, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x580, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x590, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x598, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x5a8, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x5b0, 87, 0x1dd6020, operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0xb8, 0xff4, Width::U32, 32, false, operation_failure, 0x1EFD650, body_1e9fc90)) {
            return false;
        }

        if (!counted(ctx, object, 0x128, 0xda0, Width::U32, 32, false, operation_failure, 0x1EFD650, body_1ee75b0)) {
            return false;
        }

        if (!counted(ctx, object, 0x138, 0xda4, Width::U32, 32, false, operation_failure, 0x1EFD650, body_1ede9b0)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
        if (!ctx.subview(object, 0x750, 0x20, read_3, operation_failure, 0x1EFD650)) {
            return false;
        }
        if (!body_1e09c70(ctx, read_3, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
        if (!ctx.subview(object, 0xe50, 0x20, read_4, operation_failure, 0x1EFD650)) {
            return false;
        }
        if (!body_1e09c70(ctx, read_4, operation_failure)) {
            return false;
        }

        if (!block(ctx, object, 0x398, 1, 20, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!block(ctx, object, 0x3a0, 1, 20, true, 0x1EFD650, operation_failure, {})) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x4a0, 57, 0x1de0e50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x298, 333, 0x1e4acf0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2a0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2a8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2b0, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2b8, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2c0, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2c8, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2d0, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2d8, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2e0, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x2e8, 195, 0x1e9c160, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x330, 110, 0x1dc3710, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x338, 278, 0x1eb73b0, operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0xc0, 0xff8, Width::U32, 48, false, operation_failure, 0x1EFD650, {})) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3b0, 246, 0x1de5be0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3b8, 246, 0x1de5be0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x3c0, 298, 0x1ef5120, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x238, 54, 0x1dccd90, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x830, 110, 0x1dc3710, operation_failure)) {
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
        if (!ctx.subview(object, 0x860, 0x18, read_5, operation_failure, 0x1EFD650)) {
            return false;
        }
        if (!body_1eff6d0(ctx, read_5, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x878, 340, 0x1eff7e0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x8e0, 58, 0x1df1a50, operation_failure);
    }
    bool row_1efa450_pair(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(v, 8, 56, 0x1DD9270, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(v, 16, 56, 0x1DD9270, operation_failure);
    }
    bool row_1efa450_block(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!remap(ctx, v, 16, operation_failure)) {
            return false;
        }

        if (!remap(ctx, v, 20, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(v, 0, 86, 0x1DCE540, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(v, 8, 136, 0x1DD94D0, operation_failure);
    }
    bool row_remap32(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return remap(ctx, v, 0, operation_failure);
    }
    bool body_1efa450(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!string(ctx, object, 0x248, 0x1EFA450, operation_failure)) {
                return false;
            }

            if (!remap(ctx, object, 0x668, operation_failure)) {
                return false;
            }

            if (!remap(ctx, object, 0x66C, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x30, 16, read_1, operation_failure, 0x1EFA450)) {
                return false;
            }
            if (!body_1de4a00(ctx, read_1, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x240, 14, 0x1DC1680, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x100, 323, 0x1DE6910, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x108, 27, 0x1DE6B70, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x110, 27, 0x1DE6B70, operation_failure)) {
                return false;
            }

            for (const auto [at, count_at] :
                {std::pair{0x278, 0x89F}, std::pair{0x280, 0x8A0}, std::pair{0x288, 0x8A1}}) {
                if (!counted(ctx, object, at, count_at, Width::U8, 4, true, operation_failure, 0x1EFA450, remap_row)) {
                    return false;
                }
            }
            for (std::size_t at = 0x290; at <= 0x2DC; at += 4) {
                if (!remap(ctx, object, at, operation_failure)) {
                    return false;
                }
            }
            if (!block(ctx, object, 0x2E0, 20, 16, true, 0x1EFA450, operation_failure, body_1de66b0)) {
                return false;
            }

            for (const auto [at, count_at] :
                {std::pair{0x2E8, 0x8A4}, std::pair{0x2F0, 0x8A5}, std::pair{0x2F8, 0x8A6}}) {
                if (!counted(ctx, object, at, count_at, Width::U8, 8, true, operation_failure, 0x1EFA450, {})) {
                    return false;
                }
            }
            for (const auto at : {0x680, 0x684, 0x688}) {
                if (!remap(ctx, object, at, operation_failure)) {
                    return false;
                }
            }
            if (!counted(
                    ctx, object, 0x690, 0x698, Width::U8, 24, true, operation_failure, 0x1EFA450, row_1efa450_pair)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x250, 8, 0x1DDF480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x258, 8, 0x1DDF480, operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, 0x300, 0x898, Width::U16, 8, true, operation_failure, 0x1EFA450, asset_98)) {
                return false;
            }

            if (!counted(ctx, object, 0x308, 0x89A, Width::U16, 8, true, operation_failure, 0x1EFA450, asset_98)) {
                return false;
            }

            if (!block(ctx, object, 0x620, 1, 24, false, 0x1EFA450, operation_failure, body_1de5f90)) {
                return false;
            }

            for (std::size_t at = 0x628; at <= 0x650; at += 8) {
                if (!ctx.asset_pointer(object, at, 56, 0x1DD9270, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x310, 124, 0x1DC8CE0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x318, 124, 0x1DC8CE0, operation_failure)) {
                return false;
            }

            if (!block(ctx, object, 0x328, 38, 32, true, 0x1EFA450, operation_failure, row_remap32)) {
                return false;
            }

            for (const auto at : {0x338, 0x378, 0x3C0, 0x400, 0x448, 0x488, 0x4D0, 0x510}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!ctx.subview(object, at, 64, read_2, operation_failure, 0x1EFA450)) {
                    return false;
                }
                if (!body_1f024e0(ctx, read_2, operation_failure)) {
                    return false;
                }
            }
            if (!block(ctx, object, 0x550, 38, 0x130, true, 0x1EFA450, operation_failure, row_1efa450_block)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x558, 399, 0x1DE5720, operation_failure)) {
                return false;
            }

            for (const auto at : {0x560, 0x568, 0x570, 0x578}) {
                if (!string(ctx, object, at, 0x1EFA450, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x580, 14, 0x1DC1680, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x588, 14, 0x1DC1680, operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, 0x590, 0x8DA, Width::U8, 16, true, operation_failure, 0x1EFA450, {})) {
                return false;
            }
            if (!ctx.asset_pointer(object, 0x618, 110, 0x1DC3710, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x658, 246, 0x1DE5BE0, operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, 0x8F8, 0x8F6, Width::U8, 8, true, operation_failure, 0x1EFA450, {})) {
                return false;
            }
            return counted(
                ctx, object, 0x918, 0x911, Width::U8, 16, false, operation_failure, 0x1EFA450, weapon_union_row);
        }, operation_failure);
    }
    bool body_1efc910(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!string(ctx, object, 8, 0x1EFC910, operation_failure)) {
                return false;
            }

            if (!block(ctx, object, 0x18, 1, 0x11E0, true, 0x1EFC910, operation_failure, body_1efd650)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20, 57, 0x1DE0E50, operation_failure)) {
                return false;
            }

            if (!string(ctx, object, 0x38, 0x1EFC910, operation_failure)) {
                return false;
            }

            if (!block(ctx, object, 0x40, 1, 0x100, true, 0x1EFC910, operation_failure, {})) {
                return false;
            }
            if (!block(ctx, object, 0x48, 1, 0x100, true, 0x1EFC910, operation_failure, {})) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x50, 16, read_1, operation_failure, 0x1EFC910)) {
                return false;
            }
            if (!body_1e29510(ctx, read_1, operation_failure)) {
                return false;
            }

            for (std::size_t at = 0x60; at <= 0x160; at += 16) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!ctx.subview(object, at, 16, read_2, operation_failure, 0x1EFC910)) {
                    return false;
                }
                if (!body_1de60a0(ctx, read_2, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x170; at <= 0x270; at += 16) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!ctx.subview(object, at, 16, read_3, operation_failure, 0x1EFC910)) {
                    return false;
                }
                if (!body_1ee5080(ctx, read_3, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x280; at <= 0x360; at += 16) {
                if (!counted(ctx, object, at, at + 8, Width::U32, 8, false, operation_failure, 0x1EFC910, {})) {
                    return false;
                }
            }
            for (std::size_t at = 0x370; at <= 0x3F0; at += 8) {
                if (!ctx.asset_pointer(object, at, 56, 0x1DD9270, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!ctx.subview(object, 0x3F8, 16, read_4, operation_failure, 0x1EFC910)) {
                return false;
            }
            if (!body_1efbdc0(ctx, read_4, operation_failure)) {
                return false;
            }

            for (const auto at : {0x410, 0x418}) {
                if (!counted(ctx, object, at, 0x40C, Width::U32, 4, true, operation_failure, 0x1EFC910, remap_row)) {
                    return false;
                }
            }
            if (!counted(
                    ctx, object, 0x420, 0x430, Width::U32, 24, false, operation_failure, 0x1EFC910, body_1e78130)) {
                return false;
            }

            if (!counted(
                    ctx, object, 0x428, 0x434, Width::U32, 24, false, operation_failure, 0x1EFC910, body_1e78380)) {
                return false;
            }

            if (!counted(ctx, object, 0x438, 0x526, Width::U8, 8, false, operation_failure, 0x1EFC910, {})) {
                return false;
            }
            for (const auto at : {0x440, 0x448, 0x450}) {
                if (!ctx.asset_pointer(object, at, 10, 0x1DC1420, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x458, 0x460, 0x468, 0x470, 0x478}) {
                if (!ctx.asset_pointer(object, at, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x480, 0x488, 0x490, 0x498}) {
                if (!string(ctx, object, at, 0x1EFC910, operation_failure)) {
                    return false;
                }
            }
            if (!block(ctx, object, 0x4A0, 1, 16, false, 0x1EFC910, operation_failure, body_1ddbe40)) {
                return false;
            }

            return counted(ctx, object, 0x4D0, 0x4D8, Width::U32, 8, false, operation_failure, 0x1EFC910, {});
        }, operation_failure);
    }
    bool body_1efc210(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!ctx.asset_pointer(object, 0x38, 8, 0x1DDF480, operation_failure)) {
                return false;
            }

            for (std::size_t at = 0x40; at <= 0xC0; at += 8) {
                if (!ctx.asset_pointer(object, at, 56, 0x1DD9270, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0xC8; at <= 0x148; at += 8) {
                if (!ctx.asset_pointer(object, at, 158, 0x1DE4BF0, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x150; at <= 0x188; at += 8) {
                if (!ctx.asset_pointer(object, at, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }
            }
            if (!string(ctx, object, 0x198, 0x1EFC210, operation_failure)) {
                return false;
            }

            if (!string(ctx, object, 0x190, 0x1EFC210, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1A0, 113, 0x1DF9D40, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x1B0, 32, read_1, operation_failure, 0x1EFC210)) {
                return false;
            }
            if (!properties(ctx, read_1, operation_failure)) {
                return false;
            }

            std::uint64_t read_2;
            if (!ctx.field<std::uint64_t>(object, 0x1A8, read_2, operation_failure, 0x1EFC210)) {
                return false;
            }
            if (read_2 != 0) {
                std::uint32_t count;
                if (!ctx.field<std::uint32_t>(object, 0x1D8, count, operation_failure, 0x1EFC210)) {
                    return false;
                }
                if (!block(ctx, object, 0x1A8, count, 8, true, 0x1EFC210, operation_failure, asset_56)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    /** @brief 读取 536B 蓝图根所引用的 208B 部件对表，保留每对引用的原生类型。 */
    static bool blueprint_attachment_pairs(Context &c, View table, diagnostics::Failure &failure) {
        // MP 01D877A0：16 个非空槽按原顺序无条件读取数组，记录宽度为 16B。
        constexpr auto reader = 0x1d877a0;
        for (std::size_t i = 0; i < 16; ++i) {
            if (!counted(c,
                    table,
                    8 + i * 8,
                    0x8c + i * 4,
                    Width::U32,
                    16,
                    false,
                    failure,
                    reader,
                    [](Context &c, View pair, diagnostics::Failure &failure) {
                return c.asset_pointer(pair, 0, 56, 0x1c502b0, failure) &&
                    c.asset_pointer(pair, 8, 158, 0x1c5ca30, failure);
            })) {
                return false;
            }
        }
        return true;
    }
    bool body_blueprint_attachment_arrays(Context &c, View v, diagnostics::Failure &operation_failure) {
        // MP 0x1db84c0 在 +0x1a8 增加第二个资源引用，数组描述和计数分别移动。
        const bool root560 = v.size == 0x230;
        const auto slot_shift = root560 ? 8u : 0u;
        const auto shift = root560 ? 16u : v.size == 0x218 ? 8u : 0u;
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t at = 0x40; at <= 0xc0; at += 8) {
                if (!c.asset_pointer(v, at, 56, 0x1e40f40, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0xc8; at <= 0x148; at += 8) {
                if (!c.asset_pointer(v, at, 158, 0x1e4d770, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x150; at <= 0x188; at += 8) {
                if (!c.asset_pointer(v, at, 14, 0x1e29540, operation_failure)) {
                    return false;
                }
            }
            if (!string(c, v, 0x198, 0x1f75720, operation_failure)) {
                return false;
            }

            if (!string(c, v, 0x190, 0x1f75720, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 0x1a0, 113, 0x1e63cb0, operation_failure)) {
                return false;
            }
            if (root560 && !c.asset_pointer(v, 0x1a8, 113, 0x1ca1f90, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0x1b8 + shift, 32, read_1, operation_failure, 0x1f75720)) {
                return false;
            }
            if (!properties(c, read_1, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    v,
                    0x1a8 + slot_shift,
                    0x1e0 + shift,
                    Width::U32,
                    8,
                    true,
                    operation_failure,
                    0x1f75720,
                    asset_56)) {
                return false;
            }

            if (!counted(c,
                    v,
                    0x1b0 + slot_shift,
                    0x1e4 + shift,
                    Width::U32,
                    8,
                    true,
                    operation_failure,
                    0x1f75720,
                    asset_56)) {
                return false;
            }
            // MP 01D88F13 的非空字段在两组可选附件之后读取。528B 布局的 +0x1B8 是内嵌对象。
            return v.size == 0x210 ||
                block(
                    c, v, 0x1b8 + slot_shift, 1, 208, false, 0x1d88f13, operation_failure, blueprint_attachment_pairs);
        }, operation_failure);
    }
    bool body_1de4e50(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (object.size == 0x1b8) {
            if (diagnostics::Failure validation_failure;
                !ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                constexpr auto rva = 0x1e4d9e0u;
                for (std::size_t at = 0x148; at <= 0x170; at += 8) {
                    if (!c.asset_pointer(object, at, 14, 0x1e29540, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(object, 0x178, 68, 0x1e42730, operation_failure)) {
                    return false;
                }

                for (const auto at : {0xc0, 0xc8}) {
                    if (!c.asset_pointer(object, at, 222, 0x1e456f0, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(object, 0xd0, 88, 0x1e4df60, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(object, 0, 323, 0x1e4f530, operation_failure)) {
                    return false;
                }

                for (const auto at : {8, 16}) {
                    if (!c.asset_pointer(object, at, 27, 0x1e4f7a0, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(object, 0x68, 399, 0x1e4e2a0, operation_failure)) {
                    return false;
                }

                for (const auto at : {0xe8, 0xf0}) {
                    if (!c.asset_pointer(object, at, 98, 0x1e4e510, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {0xf8, 0x100, 0x108, 0x110}) {
                    if (!c.asset_pointer(object, at, 77, 0x1e45e00, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {0x118, 0x120}) {
                    if (!c.asset_pointer(object, at, 53, 0x1e297b0, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {0x128, 0x130, 0x138, 0x140}) {
                    if (!string(c, object, at, rva, operation_failure)) {
                        return false;
                    }
                }
                if (!remap(c, object, 0x180, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(object, 0xd8, 110, 0x1e2b270, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(object, 0x20, 32, read_1, operation_failure, 0x1f15040)) {
                    return false;
                }
                if (!properties(c, read_1, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(object, 0xe0, 246, 0x1e4e780, operation_failure)) {
                    return false;
                }

                return counted(c,
                    object,
                    0xb8,
                    0x1a1,
                    Width::U8,
                    16,
                    true,
                    operation_failure,
                    rva,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 8, 279, 0x1e5beb0, operation_failure);
                });
            }, validation_failure)) {
                operation_failure = validation_failure;
                return false;
            }

            return true;
        }
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto at : {0x80, 0x88, 0x90}) {
                if (!ctx.asset_pointer(object, at, 8, 0x1DDF480, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x138; at <= 0x160; at += 8) {
                if (!ctx.asset_pointer(object, at, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x168, 68, 0x1DDA930, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xB0, 222, 0x1DDD540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xB8, 222, 0x1DDD540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xC0, 88, 0x1DE5400, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0, 323, 0x1DE6910, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 8, 27, 0x1DE6B70, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x10, 27, 0x1DE6B70, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x98, 8, 0x1DDF480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xA0, 8, 0x1DDF480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x68, 399, 0x1DE5720, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xD8, 98, 0x1DE5980, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xE0, 98, 0x1DE5980, operation_failure)) {
                return false;
            }

            for (const auto at : {0xE8, 0xF0, 0xF8, 0x100}) {
                if (!ctx.asset_pointer(object, at, 77, 0x1DDDBE0, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x108, 53, 0x1DC18E0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x110, 53, 0x1DC18E0, operation_failure)) {
                return false;
            }

            for (const auto at : {0x118, 0x120, 0x128, 0x130}) {
                if (!string(ctx, object, at, 0x1DE4E50, operation_failure)) {
                    return false;
                }
            }
            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(object, 0x170, read_1, operation_failure, 0x24DA830)) {
                return false;
            }
            static_cast<void>(read_1);
            std::uint32_t read_2;
            if (!ctx.physical<std::uint32_t>(read_2, operation_failure, 0x24DA830, 0x170)) {
                return false;
            }
            static_cast<void>(read_2);
            if (!ctx.asset_pointer(object, 0xC8, 110, 0x1DC3710, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!ctx.subview(object, 0x20, 32, read_3, operation_failure, 0x1DE4E50)) {
                return false;
            }
            if (!properties(ctx, read_3, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xD0, 246, 0x1DE5BE0, operation_failure)) {
                return false;
            }

            std::uint64_t read_4;
            if (!ctx.field<std::uint64_t>(object, 0xA8, read_4, operation_failure, 0x1DE4E50)) {
                return false;
            }
            if (read_4 != 0) {
                std::uint8_t count;
                if (!ctx.field<std::uint8_t>(object, 0x191, count, operation_failure, 0x1DE4E50)) {
                    return false;
                }
                if (!block(ctx, object, 0xA8, count, 16, true, 0x1DE4E50, operation_failure, attachment_variant)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
