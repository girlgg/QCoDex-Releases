#include <qcodex/localization/message.hpp>
// Literal scriptable and value/union closures from simple.rs and script.rs.
#include "zone.hpp"
#include "field_arrays.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool remap(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure, std::uint32_t rva) {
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
        bool physical_remap(
            Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, 8, read_1, operation_failure, rva)) {
                return false;
            }
            static_cast<void>(read_1);
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_2);
            return true;
        }
        bool text(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, 8, read_1, operation_failure, rva)) {
                return false;
            }
            return string_field(c, read_1, 0, 0x1ea55d0, operation_failure);
        }
        bool array32(Context &c,
            View v,
            std::size_t ptr,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c, v, ptr, read_1, stride, gate, rva, validation, operation_failure, child);
        }
        bool array8(Context &c,
            View v,
            std::size_t ptr,
            std::size_t at,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c, v, ptr, read_1, 8, true, rva, validation, operation_failure);
        }
        bool present32(Context &c,
            View v,
            std::size_t ptr,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, ptr, read_1, operation_failure, rva)) {
                return false;
            }
            if (read_1) {
                if (!array32(c, v, ptr, at, stride, gate, rva, operation_failure, child)) {
                    return false;
                }
            }

            return true;
        }
        bool union_row(Context &, View, diagnostics::Failure &operation_failure);
        bool values(Context &, View, std::size_t, std::size_t, std::uint32_t, diagnostics::Failure &operation_failure);
        bool unions(Context &c,
            View v,
            std::size_t ptr,
            std::size_t at,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return array32(c, v, ptr, at, 24, true, rva, operation_failure, union_row);
        }
        bool value_row(Context &ctx, View v, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ea4500, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t v_field_0_value;
                if (!c.field<std::int32_t>(v, 0, v_field_0_value, operation_failure, 0x1ea4500)) {
                    return false;
                }
                switch (v_field_0_value) {
                case 3: {
                    if (!text(c, v, 8, 0x1ea4500, operation_failure)) {
                        return false;
                    }

                    break;
                }
                case 2: {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                    if (!c.subview(v, 8, 16, read_2, operation_failure, 0x1ea4330)) {
                        return false;
                    }
                    if (!values(c, read_2, 8, 4, 0x1ea4330, operation_failure)) {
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
        bool values(Context &c,
            View v,
            std::size_t ptr,
            std::size_t at,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return array32(c, v, ptr, at, 40, false, rva, operation_failure, value_row);
        }
        bool variant(Context &c,
            View v,
            std::size_t tag_at,
            std::size_t ptr,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            std::uint8_t v_field_tag_at_value;
            if (!c.field<std::uint8_t>(v, tag_at, v_field_tag_at_value, operation_failure, rva)) {
                return false;
            }
            switch (v_field_tag_at_value) {
            case 1: {
                if (!c.asset_pointer(v, ptr, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                if (!c.asset_pointer(v, ptr, 114, 0x1ea3f90, operation_failure)) {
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
        bool union_body(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            switch (rva) {
            case 0: {
                return true;
            }
            case 0x1ea9900: {
                if (!values(c, v, 8, 4, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea7be0: {
                if (!values(c, v, 8, 4, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 24, 16, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 40, 32, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea9a80: {
                if (!unions(c, v, 8, 4, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 24, 16, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea9c80: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!remap(c, v, 8, operation_failure, rva)) {
                    return false;
                }

                break;
            }
            case 0x1ea9d80: {
                if (!variant(c, v, 0, 8, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 84, 0x1e4d700, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea7210: {
                if (!c.asset_pointer(v, 16, 2, 0x1e214d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 24, 262, 0x1dd3bd0, operation_failure)) {
                    return false;
                }

                if (!variant(c, v, 32, 40, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea70f0: {
                if (!c.asset_pointer(v, 16, 2, 0x1e214d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 24, 262, 0x1dd3bd0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea7390: {
                if (!variant(c, v, 9, 16, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea63b0: {
                if (!c.asset_pointer(v, 0, 6, 0x1df0a90, operation_failure)) {
                    return false;
                }

                if (!remap(c, v, 8, operation_failure, rva)) {
                    return false;
                }

                if (!unions(c, v, 48, 40, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea9e40: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!text(c, v, 16, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea9fa0: {
            }
            case 0x1eac6c0: {
                if (!remap(c, v, 0, operation_failure, rva)) {
                    return false;
                }

                break;
            }
            case 0x1eaa040: {
            }
            case 0x1eaad10: {
            }
            case 0x1eab510: {
                if (!text(c, v, 8, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaa140: {
                if (!array32(c,
                        v,
                        8,
                        0,
                        16,
                        true,
                        rva,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!remap(c, row, 0, operation_failure, 0x1eb1240)) {
                        return false;
                    }

                    return unions(c, row, 8, 4, 0x1eb1240, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 0x1eaa270: {
                if (!c.asset_pointer(v, 8, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                for (const auto at : {24, 40, 144}) {
                    if (!text(c, v, at, rva, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 152, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaa460: {
                if (!array8(c, v, 24, 7, rva, operation_failure)) {
                    return false;
                }

                if (!array8(c, v, 40, 6, rva, operation_failure)) {
                    return false;
                }

                if (!text(c, v, 56, rva, operation_failure)) {
                    return false;
                }

                if (!text(c, v, 104, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 112, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 144, 57, 0x1de0e50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 160, 222, 0x1ddd540, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaa6e0: {
                if (!c.asset_pointer(v, 96, 193, 0x1ddf750, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 120, 57, 0x1de0e50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaa790: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 57, 0x1de0e50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaaa10: {
                for (const auto at : {8, 32, 64, 88}) {
                    if (!c.asset_pointer(v, at, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 0x1eaaae0: {
                for (const auto at : {16, 48, 72}) {
                    if (!c.asset_pointer(v, at, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 0x1eaaba0: {
                if (!text(c, v, 8, rva, operation_failure)) {
                    return false;
                }

                if (!text(c, v, 24, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 85, 0x1ddb5c0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaae90: {
                if (!c.asset_pointer(v, 0, 9, 0x1e6faf0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea6e90: {
                if (!unions(c, v, 8, 0, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 24, 16, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eab0b0: {
                if (!unions(c, v, 16, 12, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 32, 24, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eab2b0: {
                if (!text(c, v, 16, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 32, 24, rva, operation_failure)) {
                    return false;
                }

                if (!unions(c, v, 48, 40, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea61b0: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea74e0: {
                for (std::size_t at = 8; at <= 136; at += 8) {
                    if (!c.asset_pointer(v, at, 10, 0x1dc1420, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 0x1eab970: {
                if (!c.asset_pointer(v, 8, 99, 0x1ead580, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaba90: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!remap(c, v, 8, operation_failure, rva)) {
                    return false;
                }

                if (!text(c, v, 16, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 90, 0x1e20830, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 40, 90, 0x1e20830, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eabca0: {
                if (!unions(c, v, 32, 28, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eabe60: {
                if (!c.asset_pointer(v, 0, 337, 0x1e7ae80, operation_failure)) {
                    return false;
                }

                const bool expanded_hud = v.size == 192;
                if (expanded_hud && !c.asset_pointer(v, 8, 145, 0x1c40670, operation_failure)) {
                    return false;
                }
                const std::size_t hud_shift = expanded_hud ? 8 : 0;
                if (!c.asset_pointer(v, 136 + hud_shift, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                for (const auto at : {144, 152, 160, 168}) {
                    if (!text(c, v, at + hud_shift, rva, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 0x1eac240: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!remap(c, v, 8, operation_failure, rva)) {
                    return false;
                }

                break;
            }
            case 0x1ea6d90: {
                if (!c.asset_pointer(v, 8, 145, 0x1dc92a0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eab710: {
                if (!array32(c,
                        v,
                        0,
                        8,
                        16,
                        true,
                        rva,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!c.asset_pointer(row, 0, 10, 0x1dc1420, operation_failure)) {
                        return false;
                    }

                    return c.asset_pointer(row, 8, 10, 0x1dc1420, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 0x1eab850: {
                if (!c.asset_pointer(v, 0, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eac4c0: {
                if (!array32(c, v, 16, 12, 4, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea7ea0: {
                if (!c.asset_pointer(v, 0, 57, 0x1de0e50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eac7e0: {
                if (!c.asset_pointer(v, 0, 84, 0x1e4d700, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ea6980: {
                if (!c.asset_pointer(v, 0, 215, 0x1ea6a30, operation_failure)) {
                    return false;
                }

                if (!remap(c, v, 8, operation_failure, rva)) {
                    return false;
                }

                break;
            }
            case 0x1eacd80: {
                if (!c.asset_pointer(v, 0, 300, 0x1e980f0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eace20: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 8, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eacfa0: {
                if (!c.asset_pointer(v, 0, 362, 0x1eaec50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1ead0c0: {
                if (!c.asset_pointer(v, 0, 159, 0x1e75790, operation_failure)) {
                    return false;
                }

                break;
            }
            case 0x1eaa890: {
                if (!text(c, v, 0, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 404, 0x1e1bfd0, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
                operation_failure = c.failure(rva,
                    0,
                    "semantic_unknown",
                    qcodex::localization::message(
                        "message.scriptables.script_union_body_is_not_translated_in_the_source"));
                return false;
            }
            }

            return true;
        }
        struct UnionCase {
            std::uint16_t tag;
            std::size_t size;
            std::uint32_t body;
        };
        constexpr UnionCase union_cases[] = {
            {0, 24, 0},
            {1, 12, 0},
            {2, 24, 0x1EA9900},
            {3, 16, 0},
            {4, 56, 0x1EA7BE0},
            {5, 40, 0x1EA9A80},
            {6, 24, 0x1EA9C80},
            {7, 32, 0x1EA9D80},
            {8, 48, 0x1EA7210},
            {9, 32, 0x1EA70F0},
            {10, 24, 0x1EA7390},
            {0xB, 72, 0x1EA63B0},
            {0xC, 48, 0x1EA9E40},
            {0xD, 8, 0x1EA9FA0},
            {0xE, 32, 0x1EAA040},
            {0xF, 16, 0x1EAA140},
            {0x10, 160, 0x1EAA270},
            {0x11, 232, 0x1EAA460},
            {0x12, 176, 0x1EAA6E0},
            {0x13, 168, 0x1EAA790},
            {0x14, 20, 0},
            {0x15, 104, 0x1EAAA10},
            {0x16, 104, 0x1EAAAE0},
            {0x17, 48, 0x1EAABA0},
            {0x18, 72, 0x1EAAD10},
            {0x19, 40, 0},
            {0x1A, 32, 0x1EAAE90},
            {0x1B, 8, 0},
            {0x1C, 2, 0},
            {0x1D, 8, 0},
            {0x1E, 40, 0x1EA6E90},
            {0x1F, 48, 0x1EAB0B0},
            {0x20, 64, 0x1EAB2B0},
            {0x21, 16, 0x1EAB510},
            {0x22, 24, 0x1EA61B0},
            {0x23, 56, 0},
            {0x24, 32, 0},
            {0x25, 60, 0},
            {0x26, 36, 0},
            {0x27, 144, 0x1EA74E0},
            {0x28, 20, 0},
            {0x29, 32, 0x1EAB970},
            {0x2A, 44, 0},
            {0x2B, 48, 0x1EABA90},
            {0x2C, 1, 0},
            {0x2D, 48, 0x1EABCA0},
            {0x2E, 16, 0},
            {0x2F, 184, 0x1EABE60},
            {0x30, 1, 0},
            {0x31, 20, 0},
            {0x32, 4, 0},
            {0x33, 16, 0x1EAC240},
            {0x34, 16, 0},
            {0x35, 2, 0},
            {0x36, 16, 0x1EA6D90},
            {0x38, 4, 0},
            {0x39, 24, 0x1EAB710},
            {0x3A, 24, 0x1EAB850},
            {0x3B, 24, 0x1EAB710},
            {0x3C, 24, 0x1EAC4C0},
            {0x3D, 1, 0},
            {0x3E, 24, 0},
            {0x3F, 16, 0},
            {0x40, 4, 0x1EAC6C0},
            {0x41, 88, 0x1EA7EA0},
            {0x42, 8, 0},
            {0x43, 16, 0},
            {0x44, 8, 0},
            {0x45, 16, 0},
            {0x46, 16, 0x1EAC7E0},
            {0x47, 32, 0x1EA6980},
            {0x48, 60, 0},
            {0x49, 24, 0},
            {0x4A, 1, 0},
            {0x4B, 16, 0},
            {0x4C, 16, 0},
            {0x4D, 8, 0},
            {0x4E, 8, 0},
            {0x4F, 16, 0},
            {0x50, 16, 0},
            {0x51, 2, 0},
            {0x52, 8, 0x1EACD80},
            {0x54, 48, 0x1EACE20},
            {0x55, 8, 0},
            {0x56, 16, 0},
            {0x57, 24, 0},
            {0x58, 8, 0x1EACFA0},
            {0x59, 36, 0},
            {0x5A, 8, 0x1EAD0C0},
            {0x5B, 24, 0},
            {0x5C, 16, 0},
            {0x5D, 16, 0},
            {0x5E, 24, 0},
            {0x5F, 48, 0x1EAA890},
            {0x60, 8, 0},
        };
        bool union_row(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return ctx.with_recursion(0x1ea81a0, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t tag;
                if (!c.field<std::uint16_t>(row, 12, tag, operation_failure, 0x1ea81a0)) {
                    return false;
                }
                std::uint64_t key;
                if (!c.field<std::uint64_t>(row, 16, key, operation_failure, 0x1ea81a0)) {
                    return false;
                }
                const auto it = std::ranges::find(union_cases, tag, &UnionCase::tag);
                if (it == std::end(union_cases) || !key) {
                    return true;
                }
                const auto body = it->body;
                const auto size = tag == 0x2f && c.alternative(WireLayout::scriptable_hud192)              ? 192
                    : (tag == 0x39 || tag == 0x3b) && c.alternative(WireLayout::scriptable_material_pairs) ? 32
                    : tag == 0x5b && c.alternative(WireLayout::scriptable_event91_body32)                ? 32
                                                                                                           : it->size;
                if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view; !array(c,
                        row,
                        16,
                        1,
                        size,
                        false,
                        0x1ea81a0,
                        validated_view,
                        operation_failure,
                        [body](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return union_body(c, v, body, operation_failure);
                })) {
                    return false;
                }

                return true;
            }, operation_failure);
        }
        bool event_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!present32(c, v, 24, 16, 24, true, 0x1eb21c0, operation_failure, union_row)) {
                return false;
            }

            std::size_t size = 0;
            Child child;
            std::uint32_t read_3;
            if (!c.field<std::uint32_t>(v, 32, read_3, operation_failure, 0x1eb2360)) {
                return false;
            }
            switch (read_3) {
            case 1: {
                size = 184;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!physical_remap(c, v, 8, 0x1eb25b0, operation_failure)) {
                        return false;
                    }

                    if (!present32(c, v, 96, 88, 1, true, 0x1eb25b0, operation_failure)) {
                        return false;
                    }

                    if (!present32(c,
                            v,
                            112,
                            104,
                            8,
                            true,
                            0x1eb25b0,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        return c.asset_pointer(row, 0, 57, 0x1de0e50, operation_failure);
                    })) {
                        return false;
                    }

                    return present32(c, v, 128, 120, 16, true, 0x1eb25b0, operation_failure);
                };
                break;
            }
            case 2: {
                size = 16;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return physical_remap(c, v, 8, 0x1eb2360, operation_failure);
                };
                break;
            }
            case 3: {
                size = 192;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!physical_remap(c, v, 8, 0x1eb2880, operation_failure)) {
                        return false;
                    }

                    for (const auto at : {104, 112, 120}) {
                        if (!string_field(c, v, at, 0x1eb2880, operation_failure)) {
                            return false;
                        }
                    }
                    if (!c.asset_pointer(v, 128, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }

                    return physical_remap(c, v, 184, 0x1eb2880, operation_failure);
                };
                break;
            }
            case 4: {
                size = 8;
                break;
            }
            case 5: {

                std::uint64_t extra_event_token;
                if (!c.field<std::uint64_t>(v, 40, extra_event_token, operation_failure, 0x1f255f0)) {
                    return false;
                }
                if (!extra_event_token || !c.alternative(WireLayout::scriptable_extra_event)) {
                    return true;
                }

                size = 12;
                break;
            }
            default: {
                return true;
            }
            }

            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 40, 1, size, false, 0x1eb2360, validated_view, operation_failure, child)) {
                return false;
            }

            return true;
        }
        bool part(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!physical_remap(c, v, 8, 0x1eb1480, operation_failure)) {
                return false;
            }

            if (!string_field(c, v, 32, 0x1eb1480, operation_failure)) {
                return false;
            }

            if (!present32(c, v, 56, 48, 48, true, 0x1eb1480, operation_failure, event_row)) {
                return false;
            }

            if (!present32(c, v, 80, 72, 1, false, 0x1eb1480, operation_failure)) {
                return false;
            }

            return present32(c,
                v,
                96,
                88,
                16,
                false,
                0x1eb1480,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1ea55d0, operation_failure);
            });
        }
        bool item(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 16, read_1, operation_failure, 0x1ea51e0)) {
                return false;
            }
            if (read_1 != 0x56) {
                return true;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(c,
                v,
                8,
                1,
                16,
                false,
                0x1ea51e0,
                operation_checked_value,
                operation_failure,
                [](Context &c, View header, diagnostics::Failure &operation_failure) -> bool {
                return array8(c, header, 0, 8, 0x1ea7790, operation_failure);
            });
        }
        bool buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!present32(c, v, 24, 16, 24, true, 0x1ea4ec0, operation_failure, item)) {
                return false;
            }

            return c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return present32(c,
                    v,
                    40,
                    32,
                    8,
                    false,
                    0x1ea4ec0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!array(c,
                            row,
                            0,
                            1,
                            24,
                            false,
                            0x1ea4ec0,
                            operation_checked_value,
                            operation_failure,
                            union_row)) {
                        return false;
                    }

                    return true;
                });
            }, operation_failure);
        }
    } // namespace
    bool walk_scriptable(Context &ctx, diagnostics::Failure &operation_failure) {
        const bool indirect_table = ctx.alternative(WireLayout::scriptable_root224);
        const bool expanded = !indirect_table && ctx.alternative(WireLayout::scriptable_root);
        const std::size_t root_size = indirect_table ? 224 : (expanded ? 232 : 216);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(root_size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (diagnostics::Failure validation_failure;
            !ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!physical_remap(c, v, 8, 0x1ea5990, operation_failure)) {
                return false;
            }

            if (!present32(c, v, 16, 12, 1, true, 0x1ea5990, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 32, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 48, read_2, operation_failure, 0x1ea5990)) {
                return false;
            }
            if (read_2) {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 100, read_1, operation_failure, 0x1ea5990)) {
                    return false;
                }
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                if (!array(c, v, 48, read_1, 112, true, 0x1ea5990, operation_checked_value, operation_failure, part)) {
                    return false;
                }
            }

            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 56, 1, 48, false, 0x1ea5990, validated_view, operation_failure, buffer)) {
                return false;
            }
            for (const auto [ptr, at] : {std::pair{64, 72}, std::pair{80, 88}}) {
                std::uint64_t read_4;
                if (!c.field<std::uint64_t>(v, ptr, read_4, operation_failure, 0x1ea5990)) {
                    return false;
                }
                if (read_4) {
                    std::uint8_t read_3;
                    if (!c.field<std::uint8_t>(v, at, read_3, operation_failure, 0x1ea5990)) {
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!array(c, v, ptr, read_3, 1, true, 0x1ea5990, operation_checked_value, operation_failure)) {
                        return false;
                    }
                }
            }
            std::uint8_t read_5;
            if (!c.field<std::uint8_t>(v, 102, read_5, operation_failure, 0x1ea5990)) {
                return false;
            }
            std::uint8_t read_6;
            if (!c.field<std::uint8_t>(v, 100, read_6, operation_failure, 0x1ea5990)) {
                return false;
            }
            const auto a = read_5, b = read_6;
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 104, a == b ? 0 : a, 1, true, 0x1ea5990, validated_view, operation_failure)) {
                return false;
            }
            if (indirect_table) {
                // 224B 根的 +0x80 可以为空；非空时沿 MP 0x1d58fb0 / 0x20f2310 读原 16B 子表头。
                std::optional<View> table;
                if (!array(c,
                        v,
                        0x80,
                        1,
                        16,
                        false,
                        0x1d59381,
                        table,
                        operation_failure,
                        [](Context &source, View header, diagnostics::Failure &failure) {
                    return field_arrays::field_array(
                        source, header, 0, field_arrays::Count::U16(8), 3, false, 0x1d59775, failure);
                })) {
                    return false;
                }
            } else if (expanded) {
                std::uint64_t present;
                if (!c.field<std::uint64_t>(v, 128, present, operation_failure, 0x1f18010)) {
                    return false;
                }
                if (present) {
                    std::uint16_t read_7;
                    if (!c.field<std::uint16_t>(v, 136, read_7, operation_failure, 0x1f18010)) {
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!array(c, v, 128, read_7, 3, false, 0x1f18010, operation_checked_value, operation_failure)) {
                        return false;
                    }
                }
            }
            const std::size_t shift = indirect_table ? 8 : (expanded ? 16 : 0);
            const std::size_t property_count_offset = expanded ? 144 : 132 + shift;
            if (!present32(c, v, 136 + shift, property_count_offset, 8, true, 0x1ea5990, operation_failure)) {
                return false;
            }

            if (!physical_remap(c, v, 144 + shift, 0x1ea5990, operation_failure)) {
                return false;
            }

            if (!present32(c,
                    v,
                    184 + shift,
                    180 + shift,
                    8,
                    true,
                    0x1ea5990,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 8, 0x1ddf480, operation_failure);
            })) {
                return false;
            }

            return c.asset_pointer(v, 192 + shift, 27, 0x1de6b70, operation_failure);
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
