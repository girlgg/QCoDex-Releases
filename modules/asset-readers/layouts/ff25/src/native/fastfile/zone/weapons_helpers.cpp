// Ordered physical calls from the frozen IW FF25 weapons source.
#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    bool body_1dc1290(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x18, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x20, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x28, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x30, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x38, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x40, 53, 0x1dc18e0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x48, 53, 0x1dc18e0, operation_failure)) {
            return false;
        }

        return string(ctx, object, 0x68, 0x1dc1290, operation_failure);
    }
    bool body_1dd9180(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!ctx.subview(object, 0x0, 0x80, read_1, operation_failure, 0x1dd9180)) {
            return false;
        }
        if (!body_1dc1290(ctx, read_1, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x80, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x88, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x90, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x98, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0xa0, 136, 0x1dd94d0, operation_failure);
    }
    bool body_1dd9bb0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!remap(ctx, object, 0x0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x20, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x40, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x60, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x80, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xe0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x100, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x120, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x140, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x160, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x180, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x1a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x1c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x1e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x200, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x220, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x240, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x260, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x280, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x2a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x2c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x2e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x300, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x320, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x340, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x360, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x380, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x3a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x3c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x3e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x400, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x420, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x440, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x460, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x480, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x4a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x4c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x4e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x500, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x520, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x540, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x560, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x580, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x5a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x5c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x5e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x600, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x620, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x640, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x660, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x680, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x6a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x6c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x6e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x700, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x720, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x740, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x760, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x780, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x7a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x7c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x7e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x800, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x820, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x840, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x860, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x880, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x8a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x8c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x8e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x900, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x920, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x940, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x960, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x980, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x9a0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x9c0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0x9e0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa00, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa20, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa40, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa60, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xa80, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xaa0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xac0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xae0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xb00, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xb20, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xb40, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xb60, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xb80, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xba0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xbc0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xbe0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc00, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc20, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc40, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc60, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xc80, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xca0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xcc0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xce0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xd00, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xd20, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xd40, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xd60, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xd80, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xda0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xdc0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xde0, operation_failure)) {
            return false;
        }

        if (!remap(ctx, object, 0xe00, operation_failure)) {
            return false;
        }

        return remap(ctx, object, 0xe20, operation_failure);
    }
    bool body_1dda890(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 68, 0x1dda930, operation_failure);
    }
    bool body_1ddb450(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x70, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x78, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x80, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x88, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xe8, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0xf0, 58, 0x1df1a50, operation_failure);
    }
    bool body_1ddc0f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x18, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x20, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x28, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x30, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x38, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x40, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x48, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x50, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x58, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x60, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x68, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x70, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x78, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x80, 56, 0x1dd9270, operation_failure);
    }
    bool body_1ddd4a0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 222, 0x1ddd540, operation_failure);
    }
    bool body_1dddb20(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 77, 0x1dddbe0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x18, 77, 0x1dddbe0, operation_failure);
    }
    bool body_1dde1b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 222, 0x1ddd540, operation_failure);
    }
    bool body_1ddf310(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x38, 8, 0x1ddf480, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x40, 56, 0x1dd9270, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x48, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x50, 193, 0x1ddf750, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x58, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x60, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x68, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x70, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x30, 193, 0x1ddf750, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x88, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x90, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x98, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0xa0, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x78, 58, 0x1df1a50, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x80, 58, 0x1df1a50, operation_failure);
    }
    bool body_1ddfe00(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 85, 0x1ddb5c0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 138, 0x1ddfec0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x18, 138, 0x1ddfec0, operation_failure);
    }
    bool body_1de06e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 10, 0x1dc1420, operation_failure);
    }
    bool body_1de0b10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 56, 0x1dd9270, operation_failure);
    }
    bool body_1de0db0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(object, 0x0, 57, 0x1de0e50, operation_failure);
    }
    bool body_1de12f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x18, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x20, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x28, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x38, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x40, 14, 0x1dc1680, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x48, 10, 0x1dc1420, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x50, 10, 0x1dc1420, operation_failure);
    }
    bool body_1de39a0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x70, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x78, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x80, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x88, 136, 0x1dd94d0, operation_failure);
    }
    bool body_1de3bf0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x8, 86, 0x1dce540, operation_failure);
    }
    bool body_1de3ca0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x10, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x18, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x20, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x28, 136, 0x1dd94d0, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x30, 136, 0x1dd94d0, operation_failure);
    }
    bool body_1de4010(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(object, 0x0, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x8, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x98, 86, 0x1dce540, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0xa0, 86, 0x1dce540, operation_failure);
    }
    bool asset_14(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 14, 0x1DC1680, operation_failure);
    }
    bool asset_54(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 54, 0x1DCCD90, operation_failure);
    }
    bool asset_157(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 157, 0x1EFBFB0, operation_failure);
    }
    bool asset_158(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 158, 0x1DE4BF0, operation_failure);
    }
    bool asset_340(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 340, 0x1EFF7E0, operation_failure);
    }
    bool asset_98(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 98, 0x1DE5980, operation_failure);
    }
    bool asset_58(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(v, 0, 58, 0x1DF1A50, operation_failure);
    }
    bool quad_136(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        for (const auto at : {0, 8, 16, 24}) {
            if (!ctx.asset_pointer(v, at, 136, 0x1DD94D0, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1ddbe40(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 8, 0, Width::U32, 8, true, operation_failure, 0x1DDBE40, asset_14);
    }
    bool body_1de60a0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1DE60A0, asset_56);
    }
    bool body_1e29510(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1E29510, asset_54);
    }
    bool body_1ee5080(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 32, true, operation_failure, 0x1EE5080, quad_136);
    }
    bool body_1efbdc0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1EFBDC0, asset_157);
    }
    bool body_1de4a00(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1DE4A00, asset_158);
    }
    bool body_1e78130(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!remap(ctx, v, 4, operation_failure)) {
            return false;
        }

        return body_1e78380(ctx, v, operation_failure);
    }
    bool body_1e78380(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        for (const auto at : {8, 16}) {
            if (!counted(ctx, v, at, 0, Width::U32, 4, true, operation_failure, 0x1E78380, remap_row)) {
                return false;
            }
        }

        return true;
    }
    bool body_1de66b0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!string(ctx, v, 0, 0x1DE66B0, operation_failure)) {
            return false;
        }

        return string(ctx, v, 8, 0x1DE66B0, operation_failure);
    }
    bool body_1f024e0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 0, 0x34, Width::U32, 4, true, operation_failure, 0x1F024E0, {})) {
            return false;
        }

        if (!counted(ctx, v, 8, 0x38, Width::U32, 4, true, operation_failure, 0x1F024E0, {})) {
            return false;
        }

        return counted(ctx, v, 16, 0x38, Width::U32, 4, true, operation_failure, 0x1F024E0, {});
    }
    bool row_1dd5f10(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 8, 0, Width::U32, 20, false, operation_failure, 0x1DD5F10, {});
    }
    bool row_1de61d0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 8, 0, Width::U32, 8, false, operation_failure, 0x1DE61D0, {});
    }
    bool row_1f05620(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 8, 0, Width::U32, 8, false, operation_failure, 0x1F05620, {});
    }
    bool body_1dd5de0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 8, 0, Width::U32, 24, false, operation_failure, 0x1DD5DE0, row_1dd5f10)) {
            return false;
        }

        for (const auto at : {16, 24, 32, 40}) {
            if (!ctx.asset_pointer(v, at, 87, 0x1DD6020, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1e9fc90(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1E9FC90, row_1dd5f10)) {
            return false;
        }

        for (const auto at : {16, 24}) {
            if (!ctx.asset_pointer(v, at, 88, 0x1DE5400, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1ede9b0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1EDE9B0, row_1dd5f10)) {
            return false;
        }

        for (const auto at : {16, 24}) {
            if (!ctx.asset_pointer(v, at, 82, 0x1EDBA80, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1ee75b0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1EE75B0, row_1dd5f10)) {
            return false;
        }

        for (const auto at : {16, 24}) {
            if (!ctx.asset_pointer(v, at, 89, 0x1EE76D0, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1de5f90(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!ctx.subview(v, 0, 16, read_1, operation_failure, 0x1DE5F90)) {
            return false;
        }
        if (!body_1de60a0(ctx, read_1, operation_failure)) {
            return false;
        }

        return counted(ctx, v, 16, 8, Width::U32, 16, true, operation_failure, 0x1DE5F90, row_1de61d0);
    }
    bool body_1decde0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::I32, 4, false, operation_failure, 0x1DECDE0, {});
    }
    bool body_1de3a70(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return block(ctx, v, 0, 1, 24, false, 0x1DE3A70, operation_failure, body_1decde0);
    }
    bool body_1e4a840(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, v, 0, 8, Width::U8, 8, true, operation_failure, 0x1E4A840, {})) {
            return false;
        }

        return counted(ctx, v, 16, 12, Width::U32, 1, true, operation_failure, 0x1E4A840, {});
    }
    bool body_1df25e0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U8, 24, true, operation_failure, 0x1DF25E0, body_1e4a840);
    }
    bool body_1f054f0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return counted(ctx, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1F054F0, asset_340);
    }
    bool body_1eff6d0(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!ctx.subview(v, 0, 16, read_1, operation_failure, 0x1EFF6D0)) {
            return false;
        }
        if (!body_1f054f0(ctx, read_1, operation_failure)) {
            return false;
        }

        return counted(ctx, v, 16, 8, Width::U32, 16, true, operation_failure, 0x1EFF6D0, row_1f05620);
    }
    bool body_1ddbc30(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        for (const auto at : {0x18, 0x20, 0x28}) {
            if (!ctx.asset_pointer(v, at, 10, 0x1DC1420, operation_failure)) {
                return false;
            }
        }
        if (!string(ctx, v, 0x30, 0x1DDBC30, operation_failure)) {
            return false;
        }

        return block(ctx, v, 0x38, 1, 16, false, 0x1DDBC30, operation_failure, body_1ddbe40);
    }
    bool body_1ddca00(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        for (const auto at : {0, 8, 16}) {
            if (!ctx.asset_pointer(v, at, 10, 0x1DC1420, operation_failure)) {
                return false;
            }
        }
        if (!string(ctx, v, 0x18, 0x1DDCA00, operation_failure)) {
            return false;
        }

        if (!block(ctx, v, 0x20, 1, 16, false, 0x1DDCA00, operation_failure, body_1ddbe40)) {
            return false;
        }

        for (const auto at : {0x40, 0x48, 0x50, 0x58}) {
            if (!ctx.asset_pointer(v, at, 136, 0x1DD94D0, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool row_script32(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        return remap(ctx, v, 0, operation_failure);
    }
    bool body_1e09c70(Context &ctx, View v, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(v, 0, 85, 0x1DDB5C0, operation_failure)) {
            return false;
        }

        return block(ctx, v, 0x18, 38, 32, true, 0x1E09C70, operation_failure, row_script32);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
