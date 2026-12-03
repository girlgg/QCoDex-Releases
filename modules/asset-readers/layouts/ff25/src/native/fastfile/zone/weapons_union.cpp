// Literal byte-tag union from weapons/union.rs; defaults consume one byte.
#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    bool weapon_union_row(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        std::uint8_t tag;
        if (!ctx.field<std::uint8_t>(object, 0, tag, operation_failure, 0x1de1e90)) {
            return false;
        }
        std::size_t size = 1;
        Child child;
        switch (tag) {
        case 0x0: {
        }
        case 0x9: {
        }
        case 0x2e: {
        }
        case 0x33: {
        }
        case 0x39: {
        }
        case 0x3e: {
        }
        case 0x55: {
        }
        case 0x61: {
        }
        case 0x62: {
        }
        case 0x76: {
        }
        case 0x8d: {
        }
        case 0xa1: {
            size = 12;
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
        case 0x26: {
        }
        case 0x44: {
        }
        case 0x5f: {
        }
        case 0x8b: {
        }
        case 0x98: {
        }
        case 0x99: {
        }
        case 0x9c: {
            size = 1;
            break;
        }
        case 0x3: {
        }
        case 0x10: {
        }
        case 0x23: {
        }
        case 0x2b: {
        }
        case 0x2c: {
        }
        case 0x30: {
        }
        case 0x31: {
        }
        case 0x36: {
        }
        case 0x37: {
        }
        case 0x53: {
        }
        case 0x96: {
        }
        case 0x9e: {
        }
        case 0xa5: {
        }
        case 0xba: {
            size = 16;
            break;
        }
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
        case 0x6: {
        }
        case 0x24: {
        }
        case 0x25: {
        }
        case 0x40: {
        }
        case 0x41: {
            size = 4;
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
        case 0xb: {
            size = 312;
            break;
        }
        case 0xe: {
            size = 68;
            break;
        }
        case 0xf: {
        }
        case 0x29: {
        }
        case 0x2a: {
        }
        case 0x5c: {
        }
        case 0x5e: {
        }
        case 0x60: {
        }
        case 0x68: {
        }
        case 0x72: {
        }
        case 0x8e: {
        }
        case 0x8f: {
        }
        case 0xa9: {
            size = 20;
            break;
        }
        case 0x11: {
        }
        case 0x1e: {
            size = 6;
            break;
        }
        case 0x12: {
            size = 72;
            child = body_1ddbc30;
            break;
        }
        case 0x13: {
        }
        case 0x15: {
        }
        case 0x3c: {
        }
        case 0x3d: {
        }
        case 0x48: {
        }
        case 0x4a: {
        }
        case 0x50: {
        }
        case 0x67: {
        }
        case 0x9b: {
        }
        case 0xb9: {
        }
        case 0xc9: {
            size = 32;
            break;
        }
        case 0x14: {
            size = 112;
            child = body_1ddca00;
            break;
        }
        case 0x16: {
        }
        case 0x91: {
        }
        case 0xa7: {
            size = 36;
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
        case 0x1b: {
        }
        case 0x2f: {
        }
        case 0x35: {
        }
        case 0x63: {
        }
        case 0x69: {
        }
        case 0x6b: {
        }
        case 0x6d: {
        }
        case 0x6f: {
            size = 52;
            break;
        }
        case 0x1c: {
            size = 1232;
            break;
        }
        case 0x1d: {
            size = 364;
            break;
        }
        case 0x1f: {
        }
        case 0x22: {
        }
        case 0x3f: {
        }
        case 0x71: {
        }
        case 0x75: {
        }
        case 0x90: {
        }
        case 0xae: {
        }
        case 0xbb: {
        }
        case 0xbc: {
        }
        case 0xbd: {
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
            size = 8;
            break;
        }
        case 0x20: {
        }
        case 0xab: {
            size = 124;
            break;
        }
        case 0x21: {
        }
        case 0x45: {
        }
        case 0x46: {
        }
        case 0x97: {
        }
        case 0xa4: {
        }
        case 0xad: {
            size = 24;
            break;
        }
        case 0x27: {
        }
        case 0x28: {
        }
        case 0xa3: {
            size = 160;
            break;
        }
        case 0x2d: {
            size = 168;
            break;
        }
        case 0x32: {
        }
        case 0x38: {
            size = 64;
            break;
        }
        case 0x34: {
            size = 3668;
            child = body_1dd9bb0;
            break;
        }
        case 0x3a: {
            size = 872;
            break;
        }
        case 0x3b: {
            size = 284;
            break;
        }
        case 0x42: {
        }
        case 0x43: {
            size = 144;
            child = body_1de39a0;
            break;
        }
        case 0x47: {
            size = 148;
            break;
        }
        case 0x49: {
        }
        case 0x4b: {
            size = 84;
            break;
        }
        case 0x4c: {
        }
        case 0x4d: {
            size = 28;
            break;
        }
        case 0x4e: {
            size = 552;
            break;
        }
        case 0x4f: {
        }
        case 0x52: {
        }
        case 0x54: {
        }
        case 0x9a: {
        }
        case 0xac: {
            size = 40;
            break;
        }
        case 0x51: {
            size = 476;
            break;
        }
        case 0x56: {
            size = 208;
            child = body_1dd9180;
            break;
        }
        case 0x57: {
            size = 16;
            child = body_1de0b10;
            break;
        }
        case 0x58: {
            size = 96;
            child = body_1de12f0;
            break;
        }
        case 0x59: {
            size = 32;
            child = body_1ddfe00;
            break;
        }
        case 0x5a: {
            size = 212;
            break;
        }
        case 0x5b: {
            size = 408;
            child = body_1ddf310;
            break;
        }
        case 0x5d: {
            size = 256;
            child = body_1ddb450;
            break;
        }
        case 0x64: {
            size = 392;
            break;
        }
        case 0x65: {
            size = 1076;
            break;
        }
        case 0x66: {
        }
        case 0x9d: {
            size = 2;
            break;
        }
        case 0x6a: {
        }
        case 0x6c: {
        }
        case 0x6e: {
        }
        case 0x70: {
            size = 60;
            break;
        }
        case 0x73: {
            size = 188;
            break;
        }
        case 0x74: {
            size = 80;
            child = body_1de3a70;
            break;
        }
        case 0x77: {
            size = 248;
            child = body_1de3bf0;
            break;
        }
        case 0x78: {
        }
        case 0x79: {
        }
        case 0x7a: {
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
            size = 176;
            child = body_1de3ca0;
            break;
        }
        case 0x8a: {
            size = 136;
            child = body_1ddc0f0;
            break;
        }
        case 0x8c: {
            size = 56;
            break;
        }
        case 0x92: {
            size = 336;
            break;
        }
        case 0x93: {
            size = 180;
            break;
        }
        case 0x94: {
        }
        case 0xb2: {
            size = 200;
            break;
        }
        case 0x95: {
            size = 176;
            break;
        }
        case 0x9f: {
            size = 128;
            break;
        }
        case 0xa0: {
            size = 76;
            break;
        }
        case 0xa2: {
            size = 472;
            child = body_1de4010;
            break;
        }
        case 0xa6: {
            size = 1524;
            break;
        }
        case 0xa8: {
            size = 112;
            break;
        }
        case 0xaa: {
            size = 1132;
            break;
        }
        case 0xaf: {
        }
        case 0xb0: {
            size = 240;
            break;
        }
        case 0xb1: {
            size = 816;
            break;
        }
        case 0xb3: {
        }
        case 0xb4: {
            size = 216;
            break;
        }
        case 0xb5: {
            size = 528;
            break;
        }
        case 0xb6: {
            size = 288;
            break;
        }
        case 0xb7: {
            size = 44;
            break;
        }
        case 0xb8: {
            size = 320;
            break;
        }
        case 0xca: {
            size = 72;
            break;
        }
        default: {
            break;
        }
        }
        return block(ctx, object, 8, 1, size, false, 0x1de1e90, operation_failure, child);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
