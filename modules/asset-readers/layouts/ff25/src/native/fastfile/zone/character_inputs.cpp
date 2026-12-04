#include <qcodex/localization/message.hpp>
// Literal operator, suit and objective input records from the frozen loaders.
#include "zone.hpp"
#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool character_array(Context &c,
            View v,
            std::size_t slot,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, slot, count, stride, gate, rva, child, false, validation, operation_failure);
        }
        template<class Count = std::uint32_t>
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, slot, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            Count n;
            if (!c.field<Count>(v, at, n, operation_failure, rva)) {
                return false;
            }
            return character_array(
                c, v, slot, static_cast<std::size_t>(n), stride, gate, rva, operation_failure, child);
        }
        bool pair325(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 325, 0x1e11ad0, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 8, 325, 0x1e11ad0, operation_failure);
        }
        bool operator211(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted<std::uint64_t>(c,
                    v,
                    48,
                    40,
                    8,
                    false,
                    0x1e7d3d0,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 212, 0x1e7dec0, operation_failure);
            })) {
                return false;
            }

            if (!c.asset_pointer(v, 56, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 64, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            for (const auto at : {72, 80, 104}) {
                if (!string_field(c, v, at, 0x1e7d3d0, operation_failure)) {
                    return false;
                }
            }
            if (!counted(c, v, 32, 24, 16, false, 0x1e7d3d0, operation_failure, pair325)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 128, 32, read_1, operation_failure, 0x1e7d3d0)) {
                return false;
            }
            if (!weapon::properties(c, read_1, operation_failure)) {
                return false;
            }

            const auto tail = v.size == 232 ? 8u : 0u;
            if (!counted<std::uint64_t>(c,
                    v,
                    192 + tail,
                    184 + tail,
                    8,
                    false,
                    0x1e7d3d0,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 388, 0x1e7e3e0, operation_failure);
            })) {
                return false;
            }

            return counted<std::uint64_t>(c,
                v,
                208 + tail,
                200 + tail,
                8,
                false,
                0x1e7d3d0,
                operation_failure,
                [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 400, 0x1e7c9f0, operation_failure);
            });
        }
        bool operator212(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, 32, read_1, operation_failure, 0x1e7e120)) {
                return false;
            }
            if (!weapon::properties(c, read_1, operation_failure)) {
                return false;
            }

            // 0x20d3ef0 读取 0xd8 字节根，属性之后的图像引用从 +0x80 开始。
            const std::size_t tail_shift = v.size == 216 ? 8 : 0;
            if (!c.asset_pointer(v, 120 + tail_shift, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!string_field(c, v, 128 + tail_shift, 0x1e7e120, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 136 + tail_shift, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 144 + tail_shift, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 152 + tail_shift, 375, 0x1dfbb80, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 160 + tail_shift, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            return counted(c, v, 176 + tail_shift, 168 + tail_shift, 16, false, 0x1e7e120, operation_failure, pair325);
        }
        bool suit(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!read_feature_data_array(ctx, object, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x590, 83, 0x1df9040, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xe88, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc38, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc40, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc48, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc50, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13c0, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13c8, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13d8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13e0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13e8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13f0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x13f8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1400, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x510, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x530, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x538, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x540, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x548, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x518, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x520, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x528, 82, 0x1edba80, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc8, 95, 0x1dcaba0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xc0, 266, 0x1dcf8c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x508, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x930, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x938, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x948, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x958, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x968, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1e88, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1e90, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1e98, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1ea0, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1ea8, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4d8, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4e0, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4f8, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x500, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4f0, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4e8, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4d0, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x668, 194, 0x1dc7fe0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x678, 194, 0x1dc7fe0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x670, 194, 0x1dc7fe0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x660, 194, 0x1dc7fe0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6c0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6c8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6d0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6d8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6e0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6e8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6f0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6f8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x700, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x708, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x710, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x720, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x718, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x728, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x730, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x738, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x740, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x748, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x750, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x758, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x760, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x768, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x770, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x778, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x780, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x788, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x790, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x798, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7a0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7a8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7b0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7b8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7c0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7c8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7d0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7d8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7e0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7e8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x7f0, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x800, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x810, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x820, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x830, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x840, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x850, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x860, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x870, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5d8, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1960, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1fb8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x570, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x578, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x580, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x588, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5c0, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x390, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3a8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x388, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3a0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x398, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3b0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3b8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3c0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3c8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5b8, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x338, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x358, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x330, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x350, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x348, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x368, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x370, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x340, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x360, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x328, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x378, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x380, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4c0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4c8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x250, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x258, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x260, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x268, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x270, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x278, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x280, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3e8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x440, 16, read_1, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_1, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, 0x450, 16, read_2, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_2, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x3e0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!ctx.subview(object, 0x480, 16, read_3, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_3, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!ctx.subview(object, 0x490, 16, read_4, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_4, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
            if (!ctx.subview(object, 0x420, 16, read_5, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_5, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
            if (!ctx.subview(object, 0x470, 16, read_6, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_6, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4b0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4b8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_7;
            if (!ctx.subview(object, 0x410, 16, read_7, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_7, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
            if (!ctx.subview(object, 0x460, 16, read_8, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_8, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_9;
            if (!ctx.subview(object, 0x430, 16, read_9, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_9, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4a0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x4a8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_10;
            if (!ctx.subview(object, 0x400, 16, read_10, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_10, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_11;
            if (!ctx.subview(object, 0x3d0, 16, read_11, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_11, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_12;
            if (!ctx.subview(object, 0x3f0, 16, read_12, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_12, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_13;
            if (!ctx.subview(object, 0x1258, 16, read_13, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_13, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5c8, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5d0, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x598, 83, 0x1df9040, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5a0, 83, 0x1df9040, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5a8, 83, 0x1df9040, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x288, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x290, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x298, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2a0, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2a8, 86, 0x1dce540, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_14;
            if (!ctx.subview(object, 0x2b0, 16, read_14, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_14, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_15;
            if (!ctx.subview(object, 0x2c0, 16, read_15, operation_failure, 0x1df25e0)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_15, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2d8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2e8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2f8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x308, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x310, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x318, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x320, 85, 0x1ddb5c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5b0, 106, 0x1dfd4b0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x550, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x558, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x560, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x568, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x608, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5f0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5e0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x600, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x610, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5e8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x618, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x620, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x628, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x630, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x638, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x640, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x648, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x5f8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View embedded;
            if (!ctx.subview(object, 0x878, 184, embedded, operation_failure, 0x1ede6f0)) {
                return false;
            }
            if (!ctx.asset_pointer(embedded, 0x0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x10, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x18, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x20, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x28, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x30, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x38, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x40, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x48, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(embedded, 0x50, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x15a8, 196, 0x1e54a30, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x15b0, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1730, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1738, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1740, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1620, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1688, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1690, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x17b8, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1828, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1898, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x18e0, 318, 0x1dfd9e0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x978, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2028, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2038, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2048, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2058, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x160, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x178, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x100, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x110, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x120, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xe8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xd0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x208, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1d8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1f0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x220, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x230, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1a8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1c0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x190, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x130, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x148, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x680, 199, 0x1dc84a0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x690, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x698, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x650, 366, 0x1dc8240, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x168, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x170, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x180, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x188, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x108, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x118, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x128, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xf8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xe0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xf0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0xd8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x210, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1e0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1f8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x218, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1e8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x200, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x228, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x238, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x240, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x248, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1b0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1b8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1c8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1d0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x198, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x1a0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x138, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x140, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x150, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x158, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x688, 199, 0x1dc84a0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6a0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6a8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6b0, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x6b8, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x658, 366, 0x1dc8240, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2080, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2088, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2090, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2098, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20a0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20a8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20b0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20b8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20c0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20c8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20d0, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20d8, 90, 0x1e20830, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x20e8, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2100, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2150, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2170, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2180, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2190, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21a0, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21b0, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21c0, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21d0, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21e0, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21f0, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x21f8, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2200, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2208, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2210, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2218, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2220, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2228, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2230, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2238, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2240, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2248, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2250, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2258, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2260, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2268, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2270, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2278, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2280, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2288, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2290, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2298, 136, 0x1dd94d0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x22f0, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x22f8, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2320, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2328, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2330, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2338, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2340, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2348, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2350, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2358, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2360, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2368, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2370, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2378, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2380, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2450, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2458, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2460, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2468, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2478, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2490, 356, 0x1e6af10, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2498, 193, 0x1ddf750, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(object, 0x24a0, 193, 0x1ddf750, operation_failure);
        }
        // Ordered wire fields from the complete suit reader, including its embedded references.
        // 0 and 1 denote the existing property and remap descriptors, not asset kinds.
        std::optional<std::size_t> compact_suit_offset(std::size_t offset) {
            // Paired complete records preserve the surviving typed fields and their
            // order. These are omitted source spans and an inserted scalar word, not
            // padding to synthesize a larger header. The eight fields in [8e0,920)
            // are absent from this layout; properties retain their actual own counts.
            struct Edit {
                std::size_t first, last, inserted = 0;
            };
            static constexpr Edit edits[] = {
                {0x28, 0x30},
                {0x8e0, 0x920},
                {0xd18, 0xd38},
                {0xd50, 0xd70},
                {0x1460, 0x1464},
                {0x146c, 0x1470},
                {0x1474, 0x1478},
                {0x14c4, 0x14c4, 4},
                {0x15b4, 0x15bc},
                {0x15c4, 0x15dc},
                {0x15e8, 0x1600},
                {0x1a38, 0x1a40},
                {0x1a64, 0x1a6c},
                {0x1b90, 0x1b94},
                {0x1bb0, 0x1bb4},
                {0x1bbc, 0x1bc0},
                {0x201c, 0x2020},
            };
            std::size_t removed = 0;
            for (const auto &edit : edits) {
                if (offset < edit.first) {
                    break;
                }
                if (offset < edit.last) {
                    return {};
                }
                removed += edit.last - edit.first;
                removed -= edit.inserted;
            }
            return offset - removed;
        }
        bool expanded_suit(Context &c, View v, diagnostics::Failure &operation_failure) {
            struct Field {
                std::size_t offset;
                std::uint32_t kind, rva;
            };
            static constexpr Field fields[] = {
                {0x0, 0, 0x1f15040},
                {0x598, 83, 0x1e62e30},
                {0xf80, 136, 0x1e411b0},
                {0xcd0, 136, 0x1e411b0},
                {0xcd8, 136, 0x1e411b0},
                {0xce0, 136, 0x1e411b0},
                {0xce8, 136, 0x1e411b0},
                {0x14d8, 318, 0x1e67cf0},
                {0x14e0, 318, 0x1e67cf0},
                {0x14f0, 136, 0x1e411b0},
                {0x14f8, 136, 0x1e411b0},
                {0x1500, 136, 0x1e411b0},
                {0x1508, 136, 0x1e411b0},
                {0x1510, 136, 0x1e411b0},
                {0x1518, 136, 0x1e411b0},
                {0x518, 82, 0x1f52850},
                {0x538, 82, 0x1f52850},
                {0x540, 82, 0x1f52850},
                {0x548, 82, 0x1f52850},
                {0x550, 82, 0x1f52850},
                {0x520, 82, 0x1f52850},
                {0x528, 82, 0x1f52850},
                {0x530, 82, 0x1f52850},
                {0xd0, 95, 0x1e32d50},
                {0xc8, 266, 0x1e37df0},
                {0x510, 73, 0x1e52070},
                {0x980, 8, 0x1e47990},
                {0x988, 73, 0x1e52070},
                {0x998, 73, 0x1e52070},
                {0x9a8, 73, 0x1e52070},
                {0x9b8, 73, 0x1e52070},
                {0x2020, 318, 0x1e67cf0},
                {0x2028, 318, 0x1e67cf0},
                {0x2030, 318, 0x1e67cf0},
                {0x2038, 318, 0x1e67cf0},
                {0x2040, 318, 0x1e67cf0},
                {0x4e0, 85, 0x1e434e0},
                {0x4e8, 85, 0x1e434e0},
                {0x500, 85, 0x1e434e0},
                {0x508, 85, 0x1e434e0},
                {0x4f8, 85, 0x1e434e0},
                {0x4f0, 85, 0x1e434e0},
                {0x4d8, 85, 0x1e434e0},
                {0x670, 194, 0x1e2ffb0},
                {0x680, 194, 0x1e2ffb0},
                {0x678, 194, 0x1e2ffb0},
                {0x668, 194, 0x1e2ffb0},
                {0x6f8, 90, 0x1e8c2c0},
                {0x700, 90, 0x1e8c2c0},
                {0x708, 90, 0x1e8c2c0},
                {0x710, 90, 0x1e8c2c0},
                {0x718, 90, 0x1e8c2c0},
                {0x720, 90, 0x1e8c2c0},
                {0x728, 90, 0x1e8c2c0},
                {0x730, 90, 0x1e8c2c0},
                {0x738, 90, 0x1e8c2c0},
                {0x740, 90, 0x1e8c2c0},
                {0x748, 90, 0x1e8c2c0},
                {0x758, 90, 0x1e8c2c0},
                {0x750, 90, 0x1e8c2c0},
                {0x760, 90, 0x1e8c2c0},
                {0x768, 90, 0x1e8c2c0},
                {0x770, 90, 0x1e8c2c0},
                {0x778, 90, 0x1e8c2c0},
                {0x780, 90, 0x1e8c2c0},
                {0x788, 90, 0x1e8c2c0},
                {0x790, 90, 0x1e8c2c0},
                {0x798, 58, 0x1e5afe0},
                {0x7a0, 58, 0x1e5afe0},
                {0x7a8, 58, 0x1e5afe0},
                {0x7b0, 58, 0x1e5afe0},
                {0x7b8, 58, 0x1e5afe0},
                {0x7c0, 58, 0x1e5afe0},
                {0x7c8, 58, 0x1e5afe0},
                {0x7d0, 58, 0x1e5afe0},
                {0x7d8, 58, 0x1e5afe0},
                {0x7e0, 58, 0x1e5afe0},
                {0x7e8, 58, 0x1e5afe0},
                {0x7f0, 58, 0x1e5afe0},
                {0x7f8, 58, 0x1e5afe0},
                {0x800, 58, 0x1e5afe0},
                {0x808, 58, 0x1e5afe0},
                {0x810, 58, 0x1e5afe0},
                {0x818, 58, 0x1e5afe0},
                {0x820, 58, 0x1e5afe0},
                {0x828, 58, 0x1e5afe0},
                {0x830, 58, 0x1e5afe0},
                {0x838, 58, 0x1e5afe0},
                {0x840, 58, 0x1e5afe0},
                {0x850, 58, 0x1e5afe0},
                {0x860, 58, 0x1e5afe0},
                {0x870, 58, 0x1e5afe0},
                {0x880, 58, 0x1e5afe0},
                {0x890, 58, 0x1e5afe0},
                {0x8a0, 58, 0x1e5afe0},
                {0x8b0, 58, 0x1e5afe0},
                {0x8c0, 58, 0x1e5afe0},
                {0x5e0, 106, 0x1e676e0},
                {0x1ae0, 318, 0x1e67cf0},
                {0x2150, 136, 0x1e411b0},
                {0x578, 8, 0x1e47990},
                {0x580, 8, 0x1e47990},
                {0x588, 8, 0x1e47990},
                {0x590, 8, 0x1e47990},
                {0x5c8, 106, 0x1e676e0},
                {0x398, 86, 0x1e36960},
                {0x3b0, 86, 0x1e36960},
                {0x390, 86, 0x1e36960},
                {0x3a8, 86, 0x1e36960},
                {0x3a0, 86, 0x1e36960},
                {0x3b8, 86, 0x1e36960},
                {0x3c0, 86, 0x1e36960},
                {0x3c8, 86, 0x1e36960},
                {0x3d0, 86, 0x1e36960},
                {0x5c0, 106, 0x1e676e0},
                {0x340, 86, 0x1e36960},
                {0x360, 86, 0x1e36960},
                {0x338, 86, 0x1e36960},
                {0x358, 86, 0x1e36960},
                {0x350, 86, 0x1e36960},
                {0x370, 86, 0x1e36960},
                {0x378, 86, 0x1e36960},
                {0x348, 86, 0x1e36960},
                {0x368, 86, 0x1e36960},
                {0x330, 86, 0x1e36960},
                {0x380, 86, 0x1e36960},
                {0x388, 86, 0x1e36960},
                {0x4c8, 86, 0x1e36960},
                {0x4d0, 86, 0x1e36960},
                {0x258, 86, 0x1e36960},
                {0x260, 86, 0x1e36960},
                {0x268, 86, 0x1e36960},
                {0x270, 86, 0x1e36960},
                {0x278, 86, 0x1e36960},
                {0x280, 86, 0x1e36960},
                {0x288, 86, 0x1e36960},
                {0x3f0, 86, 0x1e36960},
                {0x448, 1, 0x1e5bc20},
                {0x458, 1, 0x1e5bc20},
                {0x3e8, 86, 0x1e36960},
                {0x488, 1, 0x1e5bc20},
                {0x498, 1, 0x1e5bc20},
                {0x428, 1, 0x1e5bc20},
                {0x478, 1, 0x1e5bc20},
                {0x4b8, 86, 0x1e36960},
                {0x4c0, 86, 0x1e36960},
                {0x418, 1, 0x1e5bc20},
                {0x468, 1, 0x1e5bc20},
                {0x438, 1, 0x1e5bc20},
                {0x4a8, 86, 0x1e36960},
                {0x4b0, 86, 0x1e36960},
                {0x408, 1, 0x1e5bc20},
                {0x3d8, 1, 0x1e5bc20},
                {0x3f8, 1, 0x1e5bc20},
                {0x1350, 1, 0x1e5bc20},
                {0x5d0, 106, 0x1e676e0},
                {0x5d8, 106, 0x1e676e0},
                {0x5a0, 83, 0x1e62e30},
                {0x5a8, 83, 0x1e62e30},
                {0x5b0, 83, 0x1e62e30},
                {0x290, 86, 0x1e36960},
                {0x298, 86, 0x1e36960},
                {0x2a0, 86, 0x1e36960},
                {0x2a8, 86, 0x1e36960},
                {0x2b0, 86, 0x1e36960},
                {0x2b8, 1, 0x1e5bc20},
                {0x2c8, 1, 0x1e5bc20},
                {0x2e0, 58, 0x1e5afe0},
                {0x2f0, 58, 0x1e5afe0},
                {0x300, 58, 0x1e5afe0},
                {0x310, 58, 0x1e5afe0},
                {0x318, 85, 0x1e434e0},
                {0x320, 85, 0x1e434e0},
                {0x328, 85, 0x1e434e0},
                {0x5b8, 106, 0x1e676e0},
                {0x558, 8, 0x1e47990},
                {0x560, 8, 0x1e47990},
                {0x568, 8, 0x1e47990},
                {0x570, 8, 0x1e47990},
                {0x610, 136, 0x1e411b0},
                {0x5f8, 136, 0x1e411b0},
                {0x5e8, 136, 0x1e411b0},
                {0x608, 136, 0x1e411b0},
                {0x618, 136, 0x1e411b0},
                {0x5f0, 136, 0x1e411b0},
                {0x620, 136, 0x1e411b0},
                {0x628, 136, 0x1e411b0},
                {0x630, 136, 0x1e411b0},
                {0x638, 136, 0x1e411b0},
                {0x640, 136, 0x1e411b0},
                {0x648, 136, 0x1e411b0},
                {0x650, 136, 0x1e411b0},
                {0x600, 136, 0x1e411b0},
                {0x8c8, 136, 0x1e411b0},
                {0x8d0, 136, 0x1e411b0},
                {0x8d8, 136, 0x1e411b0},
                {0x8e0, 136, 0x1e411b0},
                {0x8e8, 136, 0x1e411b0},
                {0x8f0, 193, 0x1e47c80},
                {0x8f8, 193, 0x1e47c80},
                {0x900, 193, 0x1e47c80},
                {0x908, 193, 0x1e47c80},
                {0x910, 193, 0x1e47c80},
                {0x918, 193, 0x1e47c80},
                {0x1710, 196, 0x1ec3130},
                {0x1718, 318, 0x1e67cf0},
                {0x1898, 193, 0x1e47c80},
                {0x18a0, 193, 0x1e47c80},
                {0x18a8, 193, 0x1e47c80},
                {0x1788, 318, 0x1e67cf0},
                {0x17f0, 193, 0x1e47c80},
                {0x17f8, 90, 0x1e8c2c0},
                {0x1920, 318, 0x1e67cf0},
                {0x1990, 318, 0x1e67cf0},
                {0x1a00, 318, 0x1e67cf0},
                {0x1a50, 318, 0x1e67cf0},
                {0x9c8, 136, 0x1e411b0},
                {0x9d0, 136, 0x1e411b0},
                {0x9d8, 136, 0x1e411b0},
                {0x9e0, 136, 0x1e411b0},
                {0x9e8, 136, 0x1e411b0},
                {0x21c0, 136, 0x1e411b0},
                {0x21d0, 136, 0x1e411b0},
                {0x21e0, 136, 0x1e411b0},
                {0x21f0, 136, 0x1e411b0},
                {0x168, 193, 0x1e47c80},
                {0x180, 193, 0x1e47c80},
                {0x108, 193, 0x1e47c80},
                {0x118, 193, 0x1e47c80},
                {0x128, 193, 0x1e47c80},
                {0xf0, 193, 0x1e47c80},
                {0xd8, 193, 0x1e47c80},
                {0x210, 193, 0x1e47c80},
                {0x1e0, 193, 0x1e47c80},
                {0x1f8, 193, 0x1e47c80},
                {0x228, 193, 0x1e47c80},
                {0x238, 193, 0x1e47c80},
                {0x1b0, 193, 0x1e47c80},
                {0x1c8, 193, 0x1e47c80},
                {0x198, 193, 0x1e47c80},
                {0x138, 193, 0x1e47c80},
                {0x150, 193, 0x1e47c80},
                {0x688, 199, 0x1e30490},
                {0x698, 193, 0x1e47c80},
                {0x6a0, 193, 0x1e47c80},
                {0x658, 366, 0x1e30220},
                {0x170, 193, 0x1e47c80},
                {0x178, 193, 0x1e47c80},
                {0x188, 193, 0x1e47c80},
                {0x190, 193, 0x1e47c80},
                {0x110, 193, 0x1e47c80},
                {0x120, 193, 0x1e47c80},
                {0x130, 193, 0x1e47c80},
                {0x100, 193, 0x1e47c80},
                {0xe8, 193, 0x1e47c80},
                {0xf8, 193, 0x1e47c80},
                {0xe0, 193, 0x1e47c80},
                {0x218, 193, 0x1e47c80},
                {0x1e8, 193, 0x1e47c80},
                {0x200, 193, 0x1e47c80},
                {0x220, 193, 0x1e47c80},
                {0x1f0, 193, 0x1e47c80},
                {0x208, 193, 0x1e47c80},
                {0x230, 193, 0x1e47c80},
                {0x240, 193, 0x1e47c80},
                {0x248, 193, 0x1e47c80},
                {0x250, 193, 0x1e47c80},
                {0x1b8, 193, 0x1e47c80},
                {0x1c0, 193, 0x1e47c80},
                {0x1d0, 193, 0x1e47c80},
                {0x1d8, 193, 0x1e47c80},
                {0x1a0, 193, 0x1e47c80},
                {0x1a8, 193, 0x1e47c80},
                {0x140, 193, 0x1e47c80},
                {0x148, 193, 0x1e47c80},
                {0x158, 193, 0x1e47c80},
                {0x160, 193, 0x1e47c80},
                {0x690, 199, 0x1e30490},
                {0x6a8, 193, 0x1e47c80},
                {0x6b0, 193, 0x1e47c80},
                {0x6b8, 193, 0x1e47c80},
                {0x6c0, 193, 0x1e47c80},
                {0x6c8, 193, 0x1e47c80},
                {0x6d0, 193, 0x1e47c80},
                {0x6d8, 193, 0x1e47c80},
                {0x6e0, 193, 0x1e47c80},
                {0x6e8, 193, 0x1e47c80},
                {0x6f0, 193, 0x1e47c80},
                {0x660, 366, 0x1e30220},
                {0x2218, 90, 0x1e8c2c0},
                {0x2220, 90, 0x1e8c2c0},
                {0x2228, 90, 0x1e8c2c0},
                {0x2230, 90, 0x1e8c2c0},
                {0x2238, 90, 0x1e8c2c0},
                {0x2240, 90, 0x1e8c2c0},
                {0x2248, 90, 0x1e8c2c0},
                {0x2250, 90, 0x1e8c2c0},
                {0x2258, 90, 0x1e8c2c0},
                {0x2260, 90, 0x1e8c2c0},
                {0x2268, 90, 0x1e8c2c0},
                {0x2270, 90, 0x1e8c2c0},
                {0x2280, 58, 0x1e5afe0},
                {0x2298, 356, 0x1edadf0},
                {0x22e8, 356, 0x1edadf0},
                {0x2308, 356, 0x1edadf0},
                {0x2318, 356, 0x1edadf0},
                {0x2328, 356, 0x1edadf0},
                {0x2338, 356, 0x1edadf0},
                {0x2348, 356, 0x1edadf0},
                {0x2358, 356, 0x1edadf0},
                {0x2368, 356, 0x1edadf0},
                {0x2378, 356, 0x1edadf0},
                {0x2388, 136, 0x1e411b0},
                {0x2390, 136, 0x1e411b0},
                {0x2398, 136, 0x1e411b0},
                {0x23a0, 136, 0x1e411b0},
                {0x23a8, 136, 0x1e411b0},
                {0x23b0, 136, 0x1e411b0},
                {0x23b8, 136, 0x1e411b0},
                {0x23c0, 136, 0x1e411b0},
                {0x23c8, 136, 0x1e411b0},
                {0x23d0, 136, 0x1e411b0},
                {0x23d8, 136, 0x1e411b0},
                {0x23e0, 136, 0x1e411b0},
                {0x23e8, 136, 0x1e411b0},
                {0x23f0, 136, 0x1e411b0},
                {0x23f8, 136, 0x1e411b0},
                {0x2400, 136, 0x1e411b0},
                {0x2408, 136, 0x1e411b0},
                {0x2410, 136, 0x1e411b0},
                {0x2418, 136, 0x1e411b0},
                {0x2420, 136, 0x1e411b0},
                {0x2428, 136, 0x1e411b0},
                {0x2430, 136, 0x1e411b0},
                {0x2488, 8, 0x1e47990},
                {0x2490, 8, 0x1e47990},
                {0x24b8, 193, 0x1e47c80},
                {0x24c0, 193, 0x1e47c80},
                {0x24c8, 193, 0x1e47c80},
                {0x24d0, 193, 0x1e47c80},
                {0x24d8, 193, 0x1e47c80},
                {0x24e0, 193, 0x1e47c80},
                {0x24e8, 193, 0x1e47c80},
                {0x24f0, 193, 0x1e47c80},
                {0x24f8, 193, 0x1e47c80},
                {0x2500, 193, 0x1e47c80},
                {0x2508, 193, 0x1e47c80},
                {0x2510, 193, 0x1e47c80},
                {0x2518, 193, 0x1e47c80},
                {0x25e8, 356, 0x1edadf0},
                {0x25f0, 356, 0x1edadf0},
                {0x25f8, 356, 0x1edadf0},
                {0x2600, 356, 0x1edadf0},
                {0x2610, 356, 0x1edadf0},
                {0x2628, 356, 0x1edadf0},
                {0x2630, 193, 0x1e47c80},
                {0x2638, 193, 0x1e47c80},
            };
            for (const auto &field : fields) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                const auto offset = v.size == 9600 ? compact_suit_offset(field.offset) : std::optional{field.offset};
                if (!offset) {
                    continue;
                }
                if (field.kind == 0) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(v, *offset, 32, read_1, operation_failure, field.rva)) {
                        return false;
                    }
                    if (!weapon::properties(c, read_1, operation_failure)) {
                        return false;
                    }

                } else if (field.kind == 1) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                    if (!c.subview(v, *offset, 16, read_2, operation_failure, field.rva)) {
                        return false;
                    }
                    if (!weapon::body_1df25e0(c, read_2, operation_failure)) {
                        return false;
                    }

                } else if (!c.asset_pointer(v, *offset, field.kind, field.rva, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {
            {81, 9424}, {211, 224}, {212, 200}, {326, 72}, {337, 392}, {373, 1088}, {388, 72}};
    } // namespace
    bool character_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_character_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.character-inputs.character_input_reader_has_not_been_migrated"));
            return false;
        }
        const auto size = kind == 81 && c.alternative(WireLayout::suit_fields)
            ? (c.alternative(WireLayout::suit_compact_fields) ? 9600 : 9832)
            : kind == 211 && c.alternative(WireLayout::operator_tail)         ? 232
            : kind == 212 && c.alternative(WireLayout::operator_skin_root216) ? 216
            : kind == 337 && c.alternative(WireLayout::objective_root360)     ? 360
                                                                              : it->size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (diagnostics::Failure validation_failure;
            !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 81: {
                if (v.size == 9424) {
                    if (!suit(c, v, operation_failure)) {
                        return false;
                    }

                } else if (!expanded_suit(c, v, operation_failure)) {
                    return false;
                }
                break;
            }
            case 211: {
                if (!operator211(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 212: {
                if (!operator212(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 326: {
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 56, read_2, operation_failure, 0x1e117a0)) {
                    return false;
                }
                if (!character_array(c,
                        v,
                        64,
                        read_2,
                        16,
                        false,
                        0x1e117a0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 8, 325, 0x1e11ad0, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 337: {
                if (!read_feature_data_array(c, v, operation_failure)) {
                    return false;
                }

                for (const auto at : {40, 48, 56, 64, 72, 80, 88, 96, 104}) {
                    if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 160, 145, 0x1dc92a0, operation_failure)) {
                    return false;
                }
                if (v.size == 360) {
                    for (const auto at : {0xb0, 0xb8, 0xc0, 0xc8}) {
                        if (!string_field(c, v, at, 0x1cfd64e, operation_failure)) {
                            return false;
                        }
                    }
                }

                break;
            }
            case 373: {
                for (std::size_t i = 0; i < 64; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    const auto at = 64 + i * 16;
                    if (!c.asset_pointer(v, at, 10, 0x1dc1420, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at + 8, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 388: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!c.subview(v, 0, 32, read_4, operation_failure, 0x1eef2a0)) {
                    return false;
                }
                if (!weapon::properties(c, read_4, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 48, 0x1eef2a0, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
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
