// Literal SFX physical inputs and their owned helper bodies from feature_inputs.rs.
#include "zone.hpp"
#include "auxiliary.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using auxiliary::variant_body;
        bool block(Context &c,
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
        bool script_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1ee7280)) {
                return false;
            }
            return block(c,
                v,
                0,
                read_1,
                32,
                true,
                0x1ee7280,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(row, 24, read_1, operation_failure, 0x1ee7280)) {
                    return false;
                }
                static_cast<void>(read_1);
                std::uint32_t read_2;
                if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, 24)) {
                    return false;
                }
                static_cast<void>(read_2);

                return true;
            });
        }
        bool modifiers(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t count;
            if (!c.field<std::uint32_t>(v, 16, count, operation_failure, 0x1f04c50)) {
                return false;
            }
            if (!block(c,
                    v,
                    0,
                    count,
                    16,
                    true,
                    0x1f04c50,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!c.asset_pointer(row, 0, 156, 0x1ec64e0, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(row, 8, 156, 0x1ec64e0, operation_failure);
            })) {
                return false;
            }

            return block(c, v, 8, count, 8, true, 0x1f04c50, operation_failure);
        }
        bool sfx_body(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool expanded = v.size >= 0x880;
            const std::size_t shift = v.size == 0x890 ? 0x38 : expanded ? 0x28 : v.size == 0x870 ? 0x20 : 0;
            if (!string_field(c, v, 0, 0x1f03190, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 0x5c8 + shift, 196, 0x1e54a30, operation_failure)) {
                return false;
            }

            for (const auto at : {0x5d0,
                     0x5d8,
                     0x5e0,
                     0x5e8,
                     0x5f0,
                     0x600,
                     0x608,
                     0x5f8,
                     0x610,
                     0x618,
                     0x620,
                     0x628,
                     0x630,
                     0x638,
                     0x640,
                     0x648}) {
                if (!c.asset_pointer(v, at + shift, 193, 0x1ddf750, operation_failure)) {
                    return false;
                }
            }
            if (expanded && !block(c, v, 0x840 + shift, 1, 0x200, false, 0x211ce10, operation_failure)) {
                return false;
            }
            const std::size_t table_shift = shift + (expanded ? 8 : 0);
            if (!block(c, v, 0x840 + table_shift, 1, 16, false, 0x1f03190, operation_failure, script_rows)) {
                return false;
            }

            return block(c, v, 0x848 + table_shift, 1, 24, false, 0x1f03190, operation_failure, modifiers);
        }
        bool sfx(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1f02c00;
            std::uint64_t body_reference;
            if (!c.field<std::uint64_t>(v, 0x70, body_reference, operation_failure, rva)) {
                return false;
            }
            if (body_reference && c.alternative(WireLayout::sfx_body890)) {
                // MP 01DBFA80 读入 0x890 字节，扩展块和两组行表随声效引用一起后移。
                if (!block(c, v, 0x70, 1, 0x890, false, 0x1dbfa80, operation_failure, sfx_body)) {
                    return false;
                }
            } else if (body_reference && c.alternative(WireLayout::sfx_body880)) {
                if (!block(c, v, 0x70, 1, 0x880, false, 0x211c5d0, operation_failure, sfx_body)) {
                    return false;
                }
            } else if (!variant_body(
                           c, v, 0x70, 0x850, 0x870, WireLayout::sfx_data, rva, sfx_body, operation_failure)) {
                return false;
            }

            for (const auto at : {0x78, 0x80}) {
                if (!c.asset_pointer(v, at, 88, 0x1de5400, operation_failure)) {
                    return false;
                }
            }
            if (!block(c,
                    v,
                    0x88,
                    1,
                    0x110,
                    false,
                    rva,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t at = 0; at < 0x110; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 226, 0x1e9a560, operation_failure)) {
                        return false;
                    }
                }
                return true;
            })) {
                return false;
            }

            if (!string_field(c, v, 0xa8, rva, operation_failure)) {
                return false;
            }

            for (const auto at : {0xb0, 0xb8, 0xc0}) {
                if (!c.asset_pointer(v, at, 27, 0x1de6b70, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 0xc8, 323, 0x1de6910, operation_failure)) {
                return false;
            }

            for (const auto at : {0x50, 0x58, 0x60}) {
                if (!string_field(c, v, at, rva, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 0x68, 251, 0x1ecb500, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 0x130, 404, 0x1e1bfd0, operation_failure)) {
                return false;
            }

            for (const auto at : {0x90, 0x98}) {
                if (!string_field(c, v, at, rva, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 0x20, 348, 0x1f03840, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 0x38, 350, 0x1df6dd0, operation_failure)) {
                return false;
            }

            if (!string_field(c, v, 0xa0, rva, operation_failure)) {
                return false;
            }

            for (const auto at : {0xd0, 0xd8}) {
                if (!c.asset_pointer(v, at, 191, 0x1e9ae30, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool short_pairs(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 20, read_1, operation_failure, 0x1e1e9b0)) {
                return false;
            }
            if (!block(c, v, 0, read_1, 8, false, 0x1e1e9b0, operation_failure)) {
                return false;
            }

            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(v, 22, read_2, operation_failure, 0x1e1e9b0)) {
                return false;
            }
            return block(c, v, 8, read_2, 8, false, 0x1e1e9b0, operation_failure);
        }
        bool animation_package(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1ef93d0;
            if (!block(c,
                    v,
                    8,
                    1,
                    648,
                    true,
                    rva,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(row, 616, read_1, operation_failure, 0x1ef9190)) {
                    return false;
                }
                if (!block(c, row, 624, read_1, 2, true, 0x1ef9190, operation_failure)) {
                    return false;
                }

                std::uint64_t read_2;
                if (!c.field<std::uint64_t>(row, 632, read_2, operation_failure, 0x1ef9190)) {
                    return false;
                }
                return block(c,
                    row,
                    640,
                    read_2,
                    8,
                    true,
                    0x1ef9190,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 6, 0x1df0a90, operation_failure);
                });
            })) {
                return false;
            }
            if (!auxiliary::deferred_array(c,
                    v,
                    16,
                    true,
                    0x1f72760,
                    [](Context &c, auxiliary::ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                        -> bool {
                // MP 1d84c30在+0x10读1662B；DMZ的animpkg75139也验证了该范围。
                const auto bytes = c.alternative(WireLayout::animation_package_data)
                    ? (c.alternative(WireLayout::animation_package_data1662) ? 1662u : 1650u)
                    : 1636u;
                operation_output = auxiliary::ExtentValue{1, bytes};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }

            for (const auto at : {24, 32, 40, 48, 56}) {
                if (!c.asset_pointer(v, at, 54, 0x1dccd90, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {120, 128, 136, 144}) {
                if (!c.asset_pointer(v, at, 121, 0x1e1a7f0, operation_failure)) {
                    return false;
                }
            }
            if (!block(c,
                    v,
                    152,
                    31,
                    8,
                    true,
                    rva,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 215, 0x1ea6a30, operation_failure);
            })) {
                return false;
            }

            if (!block(c, v, 160, 18, 24, true, rva, operation_failure, short_pairs)) {
                return false;
            }

            for (const auto at : {168, 176}) {
                if (!block(c,
                        v,
                        at,
                        11,
                        16,
                        true,
                        rva,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::uint16_t read_1;
                    if (!c.field<std::uint16_t>(row, 12, read_1, operation_failure, 0x1edc6d0)) {
                        return false;
                    }
                    return block(c, row, 0, read_1, 8, false, 0x1edc6d0, operation_failure);
                })) {
                    return false;
                }
            }
            if (!block(c, v, 184, 11, 24, true, rva, operation_failure, short_pairs)) {
                return false;
            }

            for (std::size_t at = 192; at < 1984; at += 64) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                if (!block(c,
                        v,
                        at,
                        8,
                        16,
                        true,
                        rva,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::int32_t read_1;
                    if (!c.field<std::int32_t>(row, 8, read_1, operation_failure, 0x1e9e290)) {
                        return false;
                    }
                    const auto count = static_cast<std::size_t>(static_cast<std::int64_t>(read_1));
                    return block(c, row, 0, count, 8, false, 0x1e9e290, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
        bool execution(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 400, 326, 0x1e11540, operation_failure)) {
                return false;
            }

            for (std::size_t at = 24; at <= 72; at += 8) {
                if (!c.asset_pointer(v, at, 121, 0x1e1a7f0, operation_failure)) {
                    return false;
                }
            }
            for (const auto start : {80, 176, 272}) {
                if (!c.asset_pointer(v, start, 112, 0x1e1b070, operation_failure)) {
                    return false;
                }

                for (const auto within : {8, 16, 24, 32}) {
                    if (!c.asset_pointer(v, start + within, 6, 0x1df0a90, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, start + 40, 54, 0x1dccd90, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, start + 48, 6, 0x1df0a90, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, start + 56, 54, 0x1dccd90, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vfx_body(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool expanded = v.size == 632;
            const std::uint32_t particle = expanded ? 0x1e5afe0 : 0x1df1a50;
            for (std::size_t at = 0; at < (expanded ? 304u : 288u); at += 8) {
                if (!c.asset_pointer(v, at, 58, particle, operation_failure)) {
                    return false;
                }
            }
            if (!block(c,
                    v,
                    expanded ? 304 : 288,
                    1,
                    272,
                    false,
                    expanded ? 0x1f80bf0 : 0x1f072c0,
                    operation_failure,
                    [expanded](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t at = 0; at < 272; at += 8) {
                    if (!c.asset_pointer(row, at, 192, expanded ? 0x1f0e2d0 : 0x1e9c680, operation_failure)) {
                        return false;
                    }
                }
                return true;
            })) {
                return false;
            }

            for (std::size_t at = expanded ? 312 : 296; at <= (expanded ? 512u : 480u); at += 8) {
                if (!c.asset_pointer(v, at, 58, particle, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, expanded ? 528 : 496, 89, expanded ? 0x1f5efe0 : 0x1ee76d0, operation_failure)) {
                return false;
            }

            if (expanded) {
                for (const auto at : {536, 552, 568, 584, 600}) {
                    if (!c.asset_pointer(v, at, 58, particle, operation_failure)) {
                        return false;
                    }
                }
            } else {
                for (const auto at : {504, 520, 536, 552}) {
                    if (!c.asset_pointer(v, at, 58, particle, operation_failure)) {
                        return false;
                    }
                }
            }
            if (!c.asset_pointer(v, expanded ? 616 : 568, 222, expanded ? 0x1e456f0 : 0x1ddd540, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, expanded ? 624 : 576, 326, expanded ? 0x1e7c4f0 : 0x1e11540, operation_failure);
        }
    } // namespace
    bool effect_inputs_supports(std::uint32_t kind) {
        return kind == 87 || kind == 88 || kind == 89 || kind == 121 || kind == 192 || kind == 196 || kind == 222 ||
            kind == 226 || kind == 323;
    }
    bool walk_effect_inputs(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(c.kind == 87    ? 1992
                    : c.kind == 88  ? 528
                    : c.kind == 89  ? 16
                    : c.kind == 121 ? 456
                    : c.kind == 192 ? 608
                    : c.kind == 196 ? 200
                    : c.kind == 222 ? 3736
                    : c.kind == 226 ? 568
                                    : 24,
                read_1,
                operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (c.kind) {
            case 88: {
                if (!sfx(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 87: {
                if (!animation_package(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 121: {
                if (!execution(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 89: {
                if (!variant_body(
                        c, v, 8, 584, 632, WireLayout::vfx_package_body, 0x1f81740, vfx_body, operation_failure)) {
                    return false;
                }

                break;
            }
            case 192: {
                for (std::size_t at = 16; at <= 584; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 8, 192, 0x1e9c680, operation_failure)) {
                    return false;
                }

                break;
            }
            case 222: {
                for (std::size_t at = 16; at < 2064; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                if (!auxiliary::deferred_array(c,
                        v,
                        2064,
                        true,
                        0x1ec1990,
                        [](Context &c,
                            auxiliary::ExtentValue &operation_output,
                            diagnostics::Failure &operation_failure) -> bool {
                    operation_output =
                        auxiliary::ExtentValue{c.alternative(WireLayout::impact_table_rows) ? 112u : 108u, 8};
                    return true;
                },
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 58, 0x1e5afe0, operation_failure);
                },
                        operation_failure)) {
                    return false;
                }

                for (std::size_t at = 2072; at < 3736; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 196: {
                for (const auto start : {8, 104}) {
                    for (std::size_t within = 0; within < 96; within += 8) {
                        if (!c.asset_pointer(v, start + within, 193, 0x1ddf750, operation_failure)) {
                            return false;
                        }
                    }
                }
                break;
            }
            case 226: {
                for (std::size_t at = 8; at < 568; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 191, 0x1e9ae30, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 323: {
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 16, read_2, operation_failure, 0x1ecca50)) {
                    return false;
                }
                if (!block(c,
                        v,
                        8,
                        read_2,
                        16,
                        false,
                        0x1ecca50,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 27, 0x1de6b70, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            }
            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
