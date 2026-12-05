// Inline weapon metadata, verified field order and native reference effects.
// Alternatives are admitted by the containing metadata range and identity.
#include "weapons.hpp"
#include <qcodex/localization/message.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    namespace {
        bool named(Context &c,
            View v,
            std::size_t at,
            std::uint32_t kind,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, at, kind, rva, operation_failure);
        }
        bool attachment(Context &c, View v, diagnostics::Failure &operation_failure) {
            return named(c, v, 0, 56, 0x1e40f40, operation_failure);
        }
        bool quad(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8, 16, 24}) {
                if (!named(c, v, at, 136, 0x1e411b0, operation_failure)) {
                    return false;
                }
            }
            return true;
        }

        bool fourteen(Context &c, View v, diagnostics::Failure &operation_failure) {
            return named(c, v, 0, 14, 0x1e29540, operation_failure);
        }
        bool descriptor14(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, Width::U32, 8, true, operation_failure, 0x1e43df0, fourteen);
        }
        bool body_bb0(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (auto at : {0, 8, 16, 24}) {
                if (!named(c, v, at, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }
            }
            for (auto at : {32, 40, 48, 56}) {
                if (!named(c, v, at, 14, 0x1e29540, operation_failure)) {
                    return false;
                }
            }
            for (auto at : {64, 72}) {
                if (!named(c, v, at, 53, 0x1e297b0, operation_failure)) {
                    return false;
                }
            }
            return string(c, v, 0x68, 0x1e29130, operation_failure);
        }
        bool row_raw20(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, Width::U32, 20, false, operation_failure, 0x1e3e780, {});
        }
        bool row48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, Width::U32, 24, false, operation_failure, 0x1e3e630, row_raw20)) {
                return false;
            }

            for (auto at : {16, 24, 32, 40}) {
                if (!named(c, v, at, 87, 0x1e3e890, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool row32_88(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1f11b90, row_raw20)) {
                return false;
            }

            for (auto at : {16, 24}) {
                if (!named(c, v, at, 88, 0x1e4df60, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool row32_89(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1f5eeb0, row_raw20)) {
                return false;
            }

            for (auto at : {16, 24}) {
                if (!named(c, v, at, 89, 0x1f5efe0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool row32_82(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, Width::U32, 24, true, operation_failure, 0x1f559a0, row_raw20)) {
                return false;
            }

            for (auto at : {16, 24}) {
                if (!named(c, v, at, 82, 0x1f52850, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool body_c30(Context &c, View v, bool root5776, diagnostics::Failure &operation_failure) {
            if (!named(c, v, 0, 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            // MP 0x1cb30a0 读取 0x4c0 字节块后直接结束该引用。
            return block(c, v, 24, 38, 32, true, 0x1e74720, operation_failure, root5776 ? Child{} : Child{remap_row});
        }
        bool asset340(Context &c, View v, diagnostics::Failure &operation_failure) {
            return named(c, v, 0, 340, 0x1f78b90, operation_failure);
        }
        bool row_raw8(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, Width::U32, 8, false, operation_failure, 0x1f7ef20, {});
        }
        bool body_d48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 8, Width::U32, 8, true, operation_failure, 0x1f7ede0, asset340)) {
                return false;
            }

            // The native descriptor visits rows only for an inline reference.
            return counted(c, v, 16, 8, Width::U32, 16, true, operation_failure, 0x1f78a70, row_raw8);
        }

        bool row_remaps24(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, Width::U32, 4, true, operation_failure, 0x1ee8990, remap_row)) {
                return false;
            }

            return counted(c, v, 16, 0, Width::U32, 4, true, operation_failure, 0x1ee8990, remap_row);
        }
        bool row_tagged_remaps24(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!remap(c, v, 4, operation_failure)) {
                return false;
            }

            return row_remaps24(c, v, operation_failure);
        }
    } // namespace
    bool body_inline_metadata(Context &c, View root, diagnostics::Failure &operation_failure) {
        const bool compact = root.size == 0x1710;
        const bool expanded = root.size == 0x1760;
        const bool root5776 = root.size == 0x1690;
        const auto field = [&](std::size_t at) {
            // MP 读取器 0x1db90c0 保留引用数组顺序，移动了末段计数和部分引用槽。
            if (root5776) {
                switch (at) {
                case 0x1717:
                    return std::size_t{0x1679};
                case 0xd68:
                case 0xd48:
                case 0xd60:
                case 0xdc8:
                    return at - 0x28;
                case 0x126c:
                case 0x1270:
                    return at - 0x4c;
                case 0x1318:
                    return std::size_t{0x12d0};
                case 0x14bc:
                case 0x14c0:
                case 0x14c4:
                case 0x14c8:
                    return at - 0xb8;
                default:
                    return at >= 0x7c8 && at <= 0x800 ? at - 8 : at;
                }
            }
            // MP46198 原根 1D6A930 明确读取 1760h，818h 新增第二个 kind278 引用。
            // 其后字段顺移 8B；尾部字节计数由实际指令定位到 1752h。
            if (expanded) {
                if (at == 0x1717) {
                    return std::size_t{0x1752};
                }
                return at >= 0x818 ? at + 8 : at;
            }
            if (!compact) {
                return at;
            }
            if (at == 0x1717) {
                return std::size_t{0x16ff};
            }
            return at >= 0x630 ? at - 8 : at;
        };
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!string(c, root, 8, 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x18), 57, 0x1e496c0, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x30), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x38), 1, 256, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            if (!block(c, root, field(0x40), 1, 256, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(root, field(0x48), 16, read_1, operation_failure, 0x1e95970)) {
                return false;
            }
            if (!counted(c, read_1, 0, 8, Width::U32, 8, true, operation_failure, 0x1e95970, asset_54)) {
                return false;
            }

            for (std::size_t at = 0x58; at < 0x168; at += 16) {
                if (!counted(c,
                        root,
                        field(at),
                        field(at + 8),
                        Width::U32,
                        8,
                        true,
                        operation_failure,
                        0x1e4ec70,
                        attachment)) {
                    return false;
                }
            }
            for (std::size_t at = 0x168; at < 0x278; at += 16) {
                if (!counted(
                        c, root, field(at), field(at + 8), Width::U32, 32, true, operation_failure, 0x1f5c7a0, quad)) {
                    return false;
                }
            }
            for (std::size_t at = 0x278; at < 0x368; at += 16) {
                if (!counted(
                        c, root, field(at), field(at + 8), Width::U32, 8, false, operation_failure, 0x1f762b0, {})) {
                    return false;
                }
            }
            for (std::size_t at = 0x368; at < 0x3f0; at += 8) {
                if (!named(c, root, field(at), 56, 0x1e40f40, operation_failure)) {
                    return false;
                }
            }
            if (!counted(c,
                    root,
                    field(0x3f0),
                    field(0x3f8),
                    Width::U32,
                    8,
                    true,
                    operation_failure,
                    0x1f752b0,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return named(c, row, 0, 157, 0x1f754b0, operation_failure);
            })) {
                return false;
            }
            if (!counted(c,
                    root,
                    field(0x408),
                    field(0x404),
                    Width::U32,
                    4,
                    true,
                    operation_failure,
                    0x1f762b0,
                    remap_row)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x410),
                    field(0x404),
                    Width::U32,
                    4,
                    true,
                    operation_failure,
                    0x1f762b0,
                    remap_row)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x418),
                    field(0x428),
                    Width::U32,
                    24,
                    false,
                    operation_failure,
                    0x1ee8990,
                    row_tagged_remaps24)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x420),
                    field(0x42c),
                    Width::U32,
                    24,
                    false,
                    operation_failure,
                    0x1ee8c00,
                    row_remaps24)) {
                return false;
            }

            if (!counted(c, root, field(0x430), field(0x1717), Width::U8, 8, false, operation_failure, 0x1f762b0, {})) {
                return false;
            }
            if (!named(c, root, field(0x438), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x440), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x448), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x450), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x458), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x460), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x468), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x470), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x478), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x480), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x488), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x490), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x498), 1, 16, false, 0x1e43df0, operation_failure, descriptor14)) {
                return false;
            }

            if (!string(c, root, field(0x540), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x958), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x928), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x930), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x938), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8d8), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8e0), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8e8), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8d0), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x850), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x860), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x858), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x868), 82, 0x1f52850, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x838), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x848), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x840), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8a8), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8c0), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8b0), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8a0), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8b8), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x548), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x538), 0x1f762b0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x558), 110, 0x1e2b270, operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x578), 16, 4, true, 0x1f762b0, operation_failure, remap_row)) {
                return false;
            }

            if (!block(c, root, field(0x580), 16, 4, true, 0x1f762b0, operation_failure, remap_row)) {
                return false;
            }

            if (!block(c, root, field(0x610), 1, 128, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            if (!block(c, root, field(0x618), 16, 8, true, 0x1f762b0, operation_failure, asset_58)) {
                return false;
            }

            if (!block(c, root, field(0x620), 1, 128, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            if (!named(c, root, field(0x5a0), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5f0), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x600), 89, 0x1f5efe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x880), 88, 0x1e4df60, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x800), 177, 0x1f26500, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5a8), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5b0), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5b8), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8f8), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5c0), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5c8), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5d0), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5d8), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5e0), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x5e8), 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x598), 145, 0x1e31330, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(root, field(0xbb0), 128, read_2, operation_failure, 0x1e29130)) {
                return false;
            }
            if (!body_bb0(c, read_2, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x968), 56, 0x1e40f40, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa98), 86, 0x1e36960, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xaa0), 86, 0x1e36960, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xcd8), 6, 0x1e5a030, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8f0), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!compact) {
                if (!named(c, root, 0x628, 58, 0x1e5afe0, operation_failure)) {
                    return false;
                }
            }
            if (!named(c, root, field(0x630), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x638), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x640), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x648), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x568), 1, 256, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            if (!block(c, root, field(0x570), 1, 256, true, 0x1f762b0, operation_failure, {})) {
                return false;
            }
            if (!named(c, root, field(0x650), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x658), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x660), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x668), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x670), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x678), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x680), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x688), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x828), 124, 0x1e30d20, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x830), 124, 0x1e30d20, operation_failure)) {
                return false;
            }

            if (!string(c, root, field(0x550), 0x1f762b0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!c.subview(root, field(0xd68), 16, read_3, operation_failure, 0x1e5bc20)) {
                return false;
            }
            if (!counted(c, read_3, 0, 8, Width::U8, 24, true, operation_failure, 0x1e5bc20, body_1e4a840)) {
                return false;
            }

            if (!named(c, root, field(0x7d0), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7d8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7e0), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x820), 138, 0x1e48480, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x818), 138, 0x1e48480, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x970), 68, 0x1e42730, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x978), 68, 0x1e42730, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x760), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x768), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x750), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x740), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x758), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x748), 77, 0x1e45e00, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x690), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7f8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x720), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x730), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x728), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x738), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x718), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x698), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7e8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7f0), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x8c8), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6b0), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6b8), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6d0), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6d8), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6e0), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6e8), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6f0), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6f8), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x700), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x708), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6c0), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6c8), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6a0), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x6a8), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7c8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x560), 288, 0x1e7cfe0, operation_failure)) {
                return false;
            }

            if (!counted(
                    c, root, field(0x530), field(0x14bc), Width::U32, 48, false, operation_failure, 0x1e3e630, row48)) {
                return false;
            }

            if (!named(c, root, field(0xa28), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa30), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa40), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa48), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa58), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa60), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa70), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa78), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa88), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xa90), 87, 0x1e3e890, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x588),
                    field(0x14c0),
                    Width::U32,
                    32,
                    false,
                    operation_failure,
                    0x1f11b90,
                    row32_88)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x5f8),
                    field(0x126c),
                    Width::U32,
                    32,
                    false,
                    operation_failure,
                    0x1f5eeb0,
                    row32_89)) {
                return false;
            }

            if (!counted(c,
                    root,
                    field(0x608),
                    field(0x1270),
                    Width::U32,
                    32,
                    false,
                    operation_failure,
                    0x1f559a0,
                    row32_82)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!c.subview(root, field(0xc30), 32, read_4, operation_failure, 0x1e74720)) {
                return false;
            }
            if (!body_c30(c, read_4, root5776, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
            if (!c.subview(root, field(0x1318), 32, read_5, operation_failure, 0x1e74720)) {
                return false;
            }
            if (!body_c30(c, read_5, root5776, operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x870), 1, 20, true, 0x1f79060, operation_failure, {})) {
                return false;
            }
            if (!block(c, root, field(0x878), 1, 20, true, 0x1f79060, operation_failure, {})) {
                return false;
            }
            if (!named(c, root, field(0x980), 57, 0x1e496c0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x770), 333, 0x1eb8d90, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x778), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x780), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x788), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x790), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x798), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7a0), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7a8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7b0), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x7b8), 85, 0x1e434e0, operation_failure)) {
                return false;
            }

            if (root5776) {
                if (!named(c, root, 0x800, 110, 0x1c68170, operation_failure)) {
                    return false;
                }
            } else if (!named(c, root, field(0x7c0), 195, 0x1f0dd70, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x808), 110, 0x1e2b270, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x810), 278, 0x1f2aa00, operation_failure)) {
                return false;
            }
            if (expanded && !named(c, root, 0x818, 278, 0x1d1e040, operation_failure)) {
                return false;
            }

            if (!counted(
                    c, root, field(0x590), field(0x14c4), Width::U32, 48, false, operation_failure, 0x1f762b0, {})) {
                return false;
            }
            if (!named(c, root, field(0x888), 246, 0x1e4e780, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x890), 246, 0x1e4e780, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x898), 298, 0x1f6e090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0x710), 54, 0x1e35090, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xd18), 110, 0x1e2b270, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
            if (!c.subview(root, field(0xd48), 24, read_6, operation_failure, 0x1f78a70)) {
                return false;
            }
            if (!body_d48(c, read_6, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xd60), 340, 0x1f78b90, operation_failure)) {
                return false;
            }

            if (!named(c, root, field(0xdc8), 58, 0x1e5afe0, operation_failure)) {
                return false;
            }

            return counted(
                c, root, field(0x528), field(0x14c8), Width::U32, 8, false, operation_failure, 0x1f762b0, {});
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
