// Compact attachment byte-tag union. Raw cases include the native default.
#include "weapons.hpp"
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    namespace {
        bool image(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, 0, 14, 0x1e29540, operation_failure);
        }
        bool image_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, Width::U32, 8, true, operation_failure, 0x1e43df0, image);
        }
        bool material_quad(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8, 16}) {
                if (!c.asset_pointer(v, at, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }
            }
            if (!string(c, v, 0x18, 0x1e44ab0, operation_failure)) {
                return false;
            }

            if (!block(c, v, 0x20, 1, 16, false, 0x1e43df0, operation_failure, image_descriptor)) {
                return false;
            }

            for (const auto at : {0x40, 0x48, 0x50, 0x58}) {
                if (!c.asset_pointer(v, at, 136, 0x1e411b0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool image_material_inputs(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8, 16, 24}) {
                if (!c.asset_pointer(v, at, 14, 0x1e29540, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x20, 0x28}) {
                if (!c.asset_pointer(v, at, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x38, 0x40}) {
                if (!c.asset_pointer(v, at, 14, 0x1e29540, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x48, 0x50}) {
                if (!c.asset_pointer(v, at, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    namespace {
        bool attachment_union(
            Context &c, View v, std::uint8_t tag, bool root1784, diagnostics::Failure &operation_failure) {
            if (root1784) {
                // MP 0x1c86f60 插入了 0x0d。原生分派中改为定长原始块的分支直接按新长度读取。
                struct RawArm {
                    std::uint8_t tag;
                    std::size_t size;
                };
                constexpr std::array overrides = {RawArm{0x0d, 0x48},
                    RawArm{0x37, 0xe54},
                    RawArm{0x3d, 0x38c},
                    RawArm{0x3e, 0x120},
                    RawArm{0x68, 0x4b8},
                    RawArm{0xaa, 0x6b4},
                    RawArm{0xae, 0x640},
                    RawArm{0xaf, 0xa4},
                    RawArm{0xb7, 0xf0},
                    RawArm{0xb8, 0xf0}};
                if (const auto arm = std::ranges::find(overrides, tag, &RawArm::tag); arm != overrides.end()) {
                    return block(c, v, 8, 1, arm->size, false, 0x1c86f60, operation_failure, {});
                }
                if (tag > 0x0d) {
                    --tag;
                }
            }
            std::size_t size = 0;
            Child child;
            switch (tag) {
            // Current callbacks preserve these frozen typed child layouts. Reuse
            // their complete reference/remap grammar rather than consuming raw bytes.
            case 0x4: {
                size = 24;
                child = body_1ddd4a0;
                break;
            }
            case 0x5: {
                size = 16;
                child = body_1dde1b0;
                break;
            }
            case 0x7: {
                size = 16;
                child = body_1dda890;
                break;
            }
            case 0x8: {
                size = 56;
                child = body_1dddb20;
                break;
            }
            case 0x12: {
                size = 72;
                child = body_1ddbc30;
                break;
            }
            case 0x19: {
                size = 208;
                child = body_1de06e0;
                break;
            }
            case 0x1a: {
                size = 16;
                child = body_1de0db0;
                break;
            }
            case 0x36: {
                size = 3668;
                child = body_1dd9bb0;
                break;
            }
            case 0x44: {
            }
            case 0x45: {
                size = 144;
                child = body_1de39a0;
                break;
            }
            case 0x58: {
                size = 208;
                child = body_1dd9180;
                break;
            }
            case 0x59: {
                size = 16;
                child = body_1de0b10;
                break;
            }
            case 0x5b: {
                size = 32;
                child = body_1ddfe00;
                break;
            }
            case 0x5d: {
                size = root1784 || c.alternative(WireLayout::attachment_root1776) ? 456 : 408;
                child = body_1ddf310;
                break;
            }
            case 0x5f: {
                size = 256;
                child = body_1ddb450;
                break;
            }
            case 0x77: {
                size = 80;
                child = body_1de3a70;
                break;
            }
            case 0x7a: {
                size = 248;
                child = body_1de3bf0;
                break;
            }
            case 0x7b: {
            }
            case 0x7c: {
            }
            case 0x7d: {
            }
            case 0x7e: {
            }
            case 0x7f: {
            }
            case 0x80: {
            }
            case 0x81: {
            }
            case 0x82: {
            }
            case 0x83: {
            }
            case 0x84: {
            }
            case 0x85: {
            }
            case 0x86: {
            }
            case 0x87: {
            }
            case 0x88: {
            }
            case 0x89: {
            }
            case 0x8a: {
            }
            case 0x8b: {
            }
            case 0x8c: {
                size = root1784 ? 184 : 176;
                child = body_1de3ca0;
                break;
            }
            case 0x8d: {
                size = 136;
                child = body_1ddc0f0;
                break;
            }
            case 0xa5: {
                size = 472;
                child = body_1de4010;
                break;
            }
            case 0x14: {
                size = 112;
                child = material_quad;
                break;
            }
            case 0x5a: {
                size = 96;
                child = image_material_inputs;
                break;
            }
            case 0x1: {
            }
            case 0x2: {
            }
            case 0xa: {
            }
            case 0xc: {
            }
            case 0xd: {
            }
            case 0x17: {
            }
            case 0x18: {
            }
            case 0x28: {
            }
            case 0x46: {
            }
            case 0x61: {
            }
            case 0x8e: {
            }
            case 0x9b: {
            }
            case 0x9c: {
            }
            case 0x9f: {
            }
            case 0xce: {
            }
            case 0xcf: {
            }
            case 0xd0: {
            }
            case 0xd1: {
            }
            case 0xd2: {
            }
            case 0xd3: {
            }
            case 0xd4: {
            }
            case 0xd5: {
            }
            case 0xd6: {
            }
            case 0xd7: {
            }
            case 0xd8: {
            }
            case 0xd9: {
            }
            case 0xda: {
            }
            case 0xdb: {
            }
            case 0xdc: {
            }
            case 0xdd: {
            }
            case 0xde: {
            }
            case 0xdf: {
            }
            case 0xe0: {
            }
            case 0xe1: {
            }
            case 0xe2: {
            }
            case 0xe3: {
            }
            case 0xe4: {
            }
            case 0xe5: {
            }
            case 0xe6: {
            }
            case 0xe7: {
            }
            case 0xe8: {
            }
            case 0xe9: {
            }
            case 0xea: {
            }
            case 0xeb: {
            }
            case 0xec: {
            }
            case 0xed: {
            }
            case 0xee: {
            }
            case 0xef: {
            }
            case 0xf0: {
            }
            case 0xf1: {
            }
            case 0xf2: {
            }
            case 0xf3: {
            }
            case 0xf4: {
            }
            case 0xf5: {
            }
            case 0xf6: {
            }
            case 0xf7: {
            }
            case 0xf8: {
            }
            case 0xf9: {
            }
            case 0xfa: {
            }
            case 0xfb: {
            }
            case 0xfc: {
            }
            case 0xfd: {
            }
            case 0xfe: {
            }
            case 0xff: {
                size = 1;
                break;
            }
            case 0x68: {
            }
            case 0xa0: {
                size = 2;
                break;
            }
            case 0x6: {
            }
            case 0x26: {
            }
            case 0x27: {
            }
            case 0x42: {
            }
            case 0x43: {
                size = 4;
                break;
            }
            case 0x11: {
            }
            case 0x1e: {
                size = 6;
                break;
            }
            case 0x1f: {
            }
            case 0x24: {
            }
            case 0x41: {
            }
            case 0x74: {
            }
            case 0x78: {
            }
            case 0x93: {
            }
            case 0xb1: {
            }
            case 0xbe: {
            }
            case 0xbf: {
            }
            case 0xc0: {
            }
            case 0xc1: {
            }
            case 0xc2: {
            }
            case 0xc3: {
            }
            case 0xc4: {
            }
            case 0xc5: {
            }
            case 0xc6: {
            }
            case 0xc7: {
            }
            case 0xc8: {
            }
            case 0xc9: {
            }
            case 0xca: {
            }
            case 0xcb: {
                size = 8;
                break;
            }
            case 0x9: {
            }
            case 0x21: {
            }
            case 0x22: {
            }
            case 0x30: {
            }
            case 0x35: {
            }
            case 0x3b: {
            }
            case 0x40: {
            }
            case 0x57: {
            }
            case 0x63: {
            }
            case 0x64: {
            }
            case 0x6a: {
            }
            case 0x79: {
            }
            case 0x90: {
            }
            case 0xa4: {
                size = 12;
                break;
            }
            case 0x3: {
            }
            case 0x10: {
            }
            case 0x25: {
            }
            case 0x2d: {
            }
            case 0x2e: {
            }
            case 0x32: {
            }
            case 0x33: {
            }
            case 0x38: {
            }
            case 0x39: {
            }
            case 0x55: {
            }
            case 0x99: {
            }
            case 0xa1: {
            }
            case 0xa8: {
            }
            case 0xbd: {
                size = 16;
                break;
            }
            case 0xf: {
            }
            case 0x2b: {
            }
            case 0x2c: {
            }
            case 0x5e: {
            }
            case 0x60: {
            }
            case 0x62: {
            }
            case 0x6b: {
            }
            case 0x75: {
            }
            case 0x91: {
            }
            case 0x92: {
            }
            case 0xac: {
                size = 20;
                break;
            }
            case 0x0: {
            }
            case 0x23: {
            }
            case 0x47: {
            }
            case 0x48: {
            }
            case 0x9a: {
            }
            case 0xa7: {
            }
            case 0xb0: {
                size = 24;
                break;
            }
            case 0x4e: {
            }
            case 0x4f: {
                size = 28;
                break;
            }
            case 0x13: {
            }
            case 0x15: {
            }
            case 0x3e: {
            }
            case 0x3f: {
            }
            case 0x4a: {
            }
            case 0x4c: {
            }
            case 0x52: {
            }
            case 0x69: {
            }
            case 0x9e: {
            }
            case 0xbc: {
            }
            case 0xcc: {
                size = 32;
                break;
            }
            case 0x16: {
            }
            case 0x94: {
            }
            case 0xaa: {
                size = 36;
                break;
            }
            case 0x51: {
            }
            case 0x54: {
            }
            case 0x56: {
            }
            case 0x9d: {
            }
            case 0xaf: {
                size = 40;
                break;
            }
            case 0xba: {
                size = 44;
                break;
            }
            case 0x1b: {
            }
            case 0x31: {
            }
            case 0x37: {
            }
            case 0x65: {
            }
            case 0x6c: {
            }
            case 0x6e: {
            }
            case 0x70: {
            }
            case 0x72: {
                size = 52;
                break;
            }
            case 0x8f: {
                size = 56;
                break;
            }
            case 0x6d: {
            }
            case 0x6f: {
            }
            case 0x71: {
            }
            case 0x73: {
                size = 60;
                break;
            }
            case 0x34: {
            }
            case 0x3a: {
                size = 64;
                break;
            }
            case 0xe: {
            }
            case 0xa3: {
                size = 76;
                break;
            }
            case 0x4b: {
            }
            case 0x4d: {
                size = 84;
                break;
            }
            case 0xcd: {
                size = 88;
                break;
            }
            case 0xab: {
                size = 112;
                break;
            }
            case 0x20: {
            }
            case 0xae: {
                size = 124;
                break;
            }
            case 0xa2: {
                size = 128;
                break;
            }
            case 0x49: {
                size = 148;
                break;
            }
            case 0x29: {
            }
            case 0x2a: {
            }
            case 0xa6: {
                size = 160;
                break;
            }
            case 0x2f: {
                size = 168;
                break;
            }
            case 0x98: {
                size = 176;
                break;
            }
            case 0x96: {
                size = 180;
                break;
            }
            case 0x76: {
                size = 188;
                break;
            }
            case 0x97: {
            }
            case 0xb5: {
                size = 200;
                break;
            }
            case 0x5c: {
                size = 212;
                break;
            }
            case 0xb6: {
            }
            case 0xb7: {
                size = 216;
                break;
            }
            case 0xb2: {
            }
            case 0xb3: {
                size = 240;
                break;
            }
            case 0x3d: {
                size = c.alternative(WireLayout::attachment_root1776) ? 288 : 284;
                break;
            }
            case 0xb9: {
                size = 288;
                break;
            }
            case 0xb: {
                size = 312;
                break;
            }
            case 0xbb: {
                size = 320;
                break;
            }
            case 0x95: {
                size = 336;
                break;
            }
            case 0x1d: {
                size = 364;
                break;
            }
            case 0x66: {
                size = 392;
                break;
            }
            case 0x53: {
                size = 476;
                break;
            }
            case 0xb8: {
                size = 528;
                break;
            }
            case 0x50: {
                size = 552;
                break;
            }
            case 0xb4: {
                size = 816;
                break;
            }
            case 0x3c: {
                size = 888;
                break;
            }
            case 0x67: {
                size = c.alternative(WireLayout::attachment_root1776) ? 1208 : 1076;
                break;
            }
            case 0x1c: {
                size = 1232;
                break;
            }
            case 0xa9: {
                size = c.alternative(WireLayout::attachment_root1776) ? 1652 : 1524;
                break;
            }
            case 0xad: {
                size = 1548;
                break;
            }
            default: {
                operation_failure = c.failure(0x1e4a860,
                    0,
                    "semantic_unknown",
                    qcodex::localization::message("message.readers.original_asset_pointer_loader_is_not_translated"));
                return false;
            }
            }
            return block(c, v, 8, 1, size, false, 0x1e4a860, operation_failure, child);
        }
    } // namespace
    bool compact_attachment_union_row(Context &c, View v, bool root1784, diagnostics::Failure &operation_failure) {
        std::uint64_t read_1;
        if (!c.field<std::uint64_t>(v, 8, read_1, operation_failure, 0x1e4a860)) {
            return false;
        }
        if (!read_1) {
            return true;
        }

        std::uint8_t read_2;
        if (!c.field<std::uint8_t>(v, 0, read_2, operation_failure, 0x1e4a860)) {
            return false;
        }
        return attachment_union(c, v, read_2, root1784, operation_failure);
    }
    bool inline_scalar_attachment_union_row(Context &c, View v, diagnostics::Failure &operation_failure) {
        std::uint64_t v_field_8_value;
        if (!c.field<std::uint64_t>(v, 8, v_field_8_value, operation_failure, 0x1e4a860)) {
            return false;
        }
        if (!v_field_8_value) {
            return true;
        }

        std::uint8_t tag;
        if (!c.field<std::uint8_t>(v, 0, tag, operation_failure, 0x1e4a860)) {
            return false;
        }
        // SP 0x1d72d50 读取 24 字节，并在 0x1d72dc1 解析偏移 0x00 的 type 222 引用。
        if (tag == 4) {
            return block(c, v, 8, 1, 24, false, 0x1d7859a, operation_failure, body_1ddd4a0);
        }
        // SP 0x1d6fd90 的 16 字节记录在 0x00 读取一个 type 68 引用。
        if (tag == 7) {
            return block(c, v, 8, 1, 16, false, 0x1d786a4, operation_failure, body_1dda890);
        }
        if (tag == 20) {
            // SP 0x1d721c0 的 112 字节头、字符串和七个引用已核验。
            // 偏移 0x20 非空时的私有子读取合同仍缺少同版指令。
            return block(c,
                v,
                8,
                1,
                112,
                false,
                0x1d787b2,
                operation_failure,
                [](Context &context, View child, diagnostics::Failure &failure) {
                std::uint64_t descriptor_owner;
                if (!context.field<std::uint64_t>(child, 0x20, descriptor_owner, failure, 0x1d722c6)) {
                    return false;
                }
                if (descriptor_owner) {
                    failure = context.failure(0x1d722c6,
                        0x20,
                        "semantic_unknown",
                        "SP attachment tag 0x14 has an active child descriptor without its original reader");
                    return false;
                }
                return material_quad(context, child, failure);
            });
        }
        // SP 0x1d6e540 的 208 字节记录先解析 0x80 字节内嵌头，再读取
        // 0x80 的 type 56 和 0x88–0xa0 的四个 type 136 引用。
        if (tag == 87) {
            return block(c, v, 8, 1, 208, false, 0x1d78ef8, operation_failure, body_1dd9180);
        }
        // SP 0x1d76990 的 16 字节记录在 0x1d76a01 读取偏移 0x00 的 type 56 引用。
        if (tag == 88) {
            return block(c, v, 8, 1, 16, false, 0x1d78334, operation_failure, body_1de0b10);
        }
        // SP 0x1d788e3 由标签 122–139 共用。0x1d79cf0 读取 176 字节，
        // 依次解析偏移 0x00–0x30 的七个 type 136 引用，与现有子读取器的字段一致。
        if (tag >= 122 && tag <= 139) {
            return block(c, v, 8, 1, 176, false, 0x1d78933, operation_failure, body_1de3ca0);
        }
        // SP 0x1d7a0d0 的 472 字节记录按 0x00、0x08、0x98、0xa0 读取 type 86。
        if (tag == 164) {
            return block(c, v, 8, 1, 472, false, 0x1d793bc, operation_failure, body_1de4010);
        }
        // 当前SP 0x1d77ec0及三个原生分派表：只收录有明确原始callback尺寸、
        // 且完整arm不调用私有子读取器的分支。0保留其它尚未翻译的真实缺口。
        // 此表只属于已验证的2552B inline-scalar根，不套用于其它attachment布局。
        static constexpr std::array<std::uint16_t, 256> scalar_bytes{{
            24,
            1,
            1,
            16,
            0,
            0,
            4,
            0,
            0,
            12,
            1,
            312,
            1,
            1,
            76,
            20,
            16,
            6,
            0,
            32,
            0,
            32,
            36,
            1,
            1,
            0,
            0,
            52,
            1232,
            364,
            6,
            8,
            124,
            12,
            24,
            8,
            16,
            4,
            4,
            1,
            160,
            160,
            20,
            20,
            16,
            16,
            168,
            12,
            52,
            16,
            16,
            64,
            12,
            0,
            52,
            16,
            16,
            64,
            12,
            888,
            284,
            32,
            32,
            12,
            8,
            4,
            4,
            0,
            0,
            1,
            24,
            24,
            148,
            32,
            84,
            32,
            84,
            28,
            28,
            552,
            40,
            32,
            476,
            40,
            16,
            40,
            12,
            0,
            0,
            0,
            0,
            212,
            0,
            20,
            0,
            20,
            1,
            20,
            12,
            12,
            52,
            392,
            1076,
            2,
            32,
            12,
            20,
            52,
            60,
            52,
            60,
            52,
            60,
            52,
            60,
            8,
            20,
            188,
            0,
            8,
            12,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            1,
            56,
            12,
            20,
            20,
            8,
            36,
            336,
            180,
            200,
            176,
            16,
            24,
            1,
            1,
            40,
            32,
            1,
            2,
            16,
            128,
            76,
            12,
            0,
            160,
            24,
            16,
            1524,
            36,
            112,
            20,
            1548,
            124,
            40,
            24,
            8,
            240,
            240,
            816,
            200,
            216,
            216,
            528,
            288,
            44,
            320,
            32,
            16,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            8,
            32,
            88,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
            1,
        }};
        const auto size = scalar_bytes[tag];
        if (!size) {
            operation_failure = c.failure(0x1d77ec0,
                0,
                "semantic_unknown",
                std::format("SP attachment union tag 0x{:02x} has no translated source reader", tag));
            return false;
        }
        return block(c, v, 8, 1, size, false, 0x1d77ec0, operation_failure, {});
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
