#include <qcodex/localization/message.hpp>
// Literal particlesystem serialization from the frozen vm.rs loader family.
#include "zone.hpp"
#include "auxiliary.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool block(Context &c,
            View v,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            // This VM family reports its multiplication failure before beginning the
            // reference. Keep its distinct error category, including dormant gates.
            if (stride && count > SIZE_MAX / stride) {
                operation_failure = c.failure(rva,
                    at,
                    "count-overflow",
                    qcodex::localization::message("message.particles.serialized_array_count_overflows_byte_size"));
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c, v, at, count, stride, gate, rva, validation, operation_failure, child);
        }
        bool signed_block(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::int32_t count;
            if (!c.field<std::int32_t>(v, count_at, count, operation_failure, rva)) {
                return false;
            }
            if (count < 0) {
                operation_failure = c.failure(rva,
                    count_at,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_array_count"));
                return false;
            }
            return block(c, v, at, count, stride, gate, rva, operation_failure, child);
        }
        bool unsigned_block(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                return false;
            }
            return block(c, v, at, read_1, stride, gate, rva, operation_failure, child);
        }
        bool descriptors(Context &c, View v, diagnostics::Failure &operation_failure) {
            return signed_block(c, v, 0, 8, 16, true, 0x1e7fbb0, operation_failure);
        }
        bool asset_pair(Context &c, View v, std::uint16_t tag, diagnostics::Failure &operation_failure) {
            std::uint32_t kind = 0, rva = 0;
            switch (tag) {
            case 2: {
            }
            case 29: {
            }
            case 73: {
            }
            case 74: {
            }
            case 75: {
            }
            case 76: {
            }
            case 77: {
            }
            case 78: {
            }
            case 79: {
            }
            case 80: {
            }
            case 81: {
                kind = 58;
                rva = 0x1df1a50;
                break;
            }
            case 4: {
            }
            case 17: {
                kind = 10;
                rva = 0x1dc1420;
                break;
            }
            case 5: {
                kind = 325;
                rva = 0x1e11ad0;
                break;
            }
            case 6: {
                kind = 342;
                rva = 0x1e5b740;
                break;
            }
            case 18: {
                kind = 9;
                rva = 0x1e6faf0;
                break;
            }
            case 20: {
            }
            case 36: {
                kind = 8;
                rva = 0x1ddf480;
                break;
            }
            case 23: {
                kind = 75;
                rva = 0x1e23200;
                break;
            }
            case 42: {
                kind = 74;
                rva = 0x1e80fa0;
                break;
            }
            case 58: {
                if (!c.asset_pointer(v, 0, 3, 0x1e8aea0, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(v, 8, 4, 0x1e8b170, operation_failure);
            }
            default: {
                return true;
            }
            }
            return c.asset_pointer(v, 0, kind, rva, operation_failure);
        }
        bool nested(Context &c, View v, std::size_t at, std::uint16_t tag, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, 16, read_1, operation_failure, 0x1e81270)) {
                return false;
            }
            return signed_block(c,
                read_1,
                0,
                8,
                16,
                true,
                0x1e81270,
                operation_failure,
                [tag](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return asset_pair(c, row, tag, operation_failure);
            });
        }
        struct TagReader {
            std::uint16_t tag;
            std::size_t size, pointer, count, nested;
            std::uint32_t rva;
        };
        constexpr TagReader tag_readers[] = {
            {0, 0x30, 0x18, 2, 0, 0x1e84740},
            {2, 0x160, 0xd0, 1, 8, 0x1e84c60},
            {4, 0x40, 0, 0, 0x20, 0x1e84f40},
            {6, 0x80, 0x50, 4, 0x68, 0x1e853e0},
            {12, 0x20, 0x18, 1, 0, 0x1e858a0},
            {17, 0x120, 0, 0, 0x10, 0x1e85b60},
            {18, 0x30, 8, 2, 0x20, 0x1e85d10},
            {20, 0x20, 0, 0, 0x10, 0x1e85f60},
            {23, 0x20, 0, 0, 0x10, 0x1e861d0},
            {29, 0x60, 0, 0, 0x50, 0x1e86760},
            {31, 0x20, 0, 0, 0x10, 0x1e869d0},
            {32, 0x20, 0x10, 1, 0, 0x1e86b00},
            {33, 0x60, 0x50, 6, 0, 0x1e86d20},
            {34, 0x60, 0x50, 5, 0, 0x1e86f50},
            {35, 0x60, 0x50, 6, 0, 0x1e87180},
            {38, 0x40, 0x38, 4, 0, 0x1e877c0},
            {42, 0x20, 0, 0, 0x10, 0x1e87c40},
            {46, 0x60, 0x10, 8, 0, 0x1e81710},
            {47, 0x20, 8, 4, 0, 0x1e81a80},
            {48, 0x30, 8, 8, 0, 0x1e81ca0},
            {50, 0x20, 8, 2, 0, 0x1e83b40},
            {51, 0x40, 8, 10, 0, 0x1e83d60},
            {53, 0x20, 8, 2, 0, 0x1e840c0},
            {54, 0x50, 0x30, 6, 0, 0x1e842e0},
            {56, 0x20, 8, 2, 0, 0x1e881a0},
            {57, 0x30, 8, 2, 0, 0x1e883c0},
            {58, 0x20, 0, 0, 0x10, 0x1e885f0},
            {60, 0x30, 8, 6, 0, 0x1e887c0},
            {61, 0x20, 8, 2, 0, 0x1e88c20},
            {62, 0x30, 8, 6, 0, 0x1e889f0},
            {63, 0x30, 0x18, 2, 0, 0x1e88e40},
            {64, 0x40, 8, 12, 0, 0x1e89070},
            {65, 0x50, 8, 6, 0, 0x1e89290},
            {67, 0x20, 8, 2, 0, 0x1e89560},
            {68, 0x20, 8, 2, 0, 0x1e8a220},
            {69, 0x40, 0x18, 7, 0, 0x1e8a550},
            {70, 0x20, 8, 2, 0, 0x1e8a660},
            {71, 0x50, 8, 6, 0, 0x1e8a440},
            {72, 0x30, 0x18, 4, 0, 0x1e8a770},
            {73, 0x80, 0, 0, 0x50, 0x1e89780},
            {74, 0x70, 0, 0, 0x50, 0x1e89960},
            {75, 0x70, 0, 0, 0x50, 0x1e89a90},
            {76, 0x80, 0, 0, 0x50, 0x1e89c30},
            {77, 0x80, 0, 0, 0x50, 0x1e89d60},
            {78, 0x80, 0, 0, 0x50, 0x1e89e90},
            {79, 0x80, 0, 0, 0x50, 0x1e89fc0},
            {80, 0x80, 0, 0, 0x50, 0x1e8a0f0},
            {81, 0x80, 0, 0, 0x50, 0x1d34080},
        };
        constexpr std::size_t expanded_tagged_group_size = 48;

        bool tagged(Context &c, View descriptor, bool expanded_group, diagnostics::Failure &operation_failure) {
            std::uint16_t tag;
            if (!c.field<std::uint16_t>(descriptor, 18, tag, operation_failure, 0x1e821d0)) {
                return false;
            }
            std::uint64_t descriptor_field_0_value;
            if (!c.field<std::uint64_t>(descriptor, 0, descriptor_field_0_value, operation_failure, 0x1e821d0)) {
                return false;
            }
            if (!descriptor_field_0_value) {
                return true;
            }

            if (const auto it = std::ranges::find(tag_readers, tag, &TagReader::tag); it != std::end(tag_readers)) {
                const auto r = *it;
                return auxiliary::deferred_array(c,
                    descriptor,
                    0,
                    true,
                    0x1e821d0,
                    [r, expanded_group](Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                        auto size = r.size;
                        // 现装 48 字节组的 tag 表 0x1df8a10：74 的数组消费者 0x1e44116 步进 0x80，
                        // 76 的 0x1e440b6 步进 0x70。两者均从模块 +0x50 核验嵌套引用。
                        if (r.tag == 74 && (expanded_group || source.alternative(WireLayout::particle_tag74_body128))) {
                            size = 128;
                        } else if (r.tag == 76 &&
                            (expanded_group || source.alternative(WireLayout::particle_tag76_body112))) {
                            size = 112;
                        }
                        extent = {1, size};
                        return true;
                    },
                    [r](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (r.tag == 2) {
                        if (!nested(c, v, r.nested, r.tag, operation_failure)) {
                            return false;
                        }
                    }
                    if (r.count) {
                        if (!block(c, v, r.pointer, r.count, 16, true, r.rva, operation_failure, descriptors)) {
                            return false;
                        }
                    }
                    if (r.nested && r.tag != 2) {
                        if (!nested(c, v, r.nested, r.tag, operation_failure)) {
                            return false;
                        }
                    }

                    return true;
                },
                    operation_failure);
            }
            std::size_t size = 0;
            Child child;
            switch (tag) {
            case 3: {
            }
            case 9: {
            }
            case 10: {
            }
            case 0x13: {
            }
            case 0x19: {
            }
            case 0x1e: {
            }
            case 0x28: {
            }
            case 0x2c: {
            }
            case 0x37: {
                size = 16;
                break;
            }
            case 8: {
            }
            case 0xd: {
            }
            case 0x15: {
            }
            case 0x18: {
            }
            case 0x27: {
            }
            case 0x31: {
            }
            case 0x34: {
            }
            case 0x3b: {
            }
            case 0x42: {
                size = 48;
                break;
            }
            case 0xb: {
                size = 80;
                break;
            }
            case 0x16: {
            }
            case 0x1a: {
            }
            case 0x1b: {
            }
            case 0x29: {
            }
            case 0x2d: {
                size = 32;
                break;
            }
            case 0x2b: {
                size = 144;
                break;
            }
            case 1: {
                size = 144;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!signed_block(c, v, 112, 120, 16, true, 0x1e84970, operation_failure)) {
                        return false;
                    }

                    return signed_block(c, v, 128, 136, 16, true, 0x1e84970, operation_failure);
                };
                break;
            }
            case 5: {
                size = 32;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 24, 325, 0x1e11ad0, operation_failure);
                };
                break;
            }
            case 7: {
                return auxiliary::deferred_array(c,
                    descriptor,
                    0,
                    true,
                    0x1ef62e0,
                    [](Context &c,
                        auxiliary::ExtentValue &operation_output,
                        diagnostics::Failure &operation_failure) -> bool {
                    operation_output =
                        auxiliary::ExtentValue{1, c.alternative(WireLayout::particle_byte_buffers) ? 112 : 96};
                    return true;
                },
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    const auto shift = v.size == 112 ? 16u : 0u;
                    if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                        return unsigned_block(c, v, 48 + shift, 72 + shift, 1, true, 0x1ef62e0, operation_failure);
                    }, operation_failure)) {
                        return false;
                    }
                    if (!unsigned_block(c, v, 56 + shift, 76 + shift, 1, true, 0x1ef62e0, operation_failure)) {
                        return false;
                    }

                    return c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                        if (!unsigned_block(c, v, 64 + shift, 80 + shift, 1, true, 0x1ef62e0, operation_failure)) {
                            return false;
                        }

                        return true;
                    }, operation_failure);
                },
                    operation_failure);
            }
            case 16: {
                size = 176;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!c.asset_pointer(v, 16, 309, 0x1e2e6e0, operation_failure)) {
                        return false;
                    }

                    if (!read_light_auxiliary(c, v, true, 0x1e87e10, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 32, 171, 0x1dfd150, operation_failure)) {
                        return false;
                    }

                    return c.asset_pointer(v, 40, 43, 0x1e2f6c0, operation_failure);
                };
                break;
            }
            case 28: {
                size = 112;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!signed_block(c, v, 80, 88, 16, true, 0x1e864e0, operation_failure)) {
                        return false;
                    }

                    return signed_block(c, v, 96, 104, 16, true, 0x1e864e0, operation_failure);
                };
                break;
            }
            case 36: {
                size = 96;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!nested(c, v, 48, 36, operation_failure)) {
                        return false;
                    }

                    if (!unsigned_block(c, v, 64, 72, 64, true, 0x1e873b0, operation_failure)) {
                        return false;
                    }

                    return block(c, v, 80, 3, 16, true, 0x1e873b0, operation_failure, descriptors);
                };
                break;
            }
            case 37: {
                size = 112;
                child = [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!signed_block(c, v, 64, 72, 16, true, 0x1e875e0, operation_failure)) {
                        return false;
                    }

                    return block(c, v, 80, 6, 16, true, 0x1e875e0, operation_failure, descriptors);
                };
                break;
            }
            case 14: {
            }
            case 15: {
                return true;
            }
            default: {
                if (tag > 80) {
                    return true;
                }
                operation_failure = c.failure(0x1e821d0,
                    tag,
                    "unimplemented-reader",
                    qcodex::localization::message(
                        "message.particles.tagged_pointed_serialization_reader_is_not_implemented_in_the_source"));
                return false;
            }
            }
            return block(c, descriptor, 0, 1, size, true, 0x1e821d0, operation_failure, child);
        }
        bool tagged_row(Context &c, View v, bool expanded_group, diagnostics::Failure &operation_failure) {
            if (!tagged(c, v, expanded_group, operation_failure)) {
                return false;
            }

            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 16, read_1, operation_failure, 0x1e820b0)) {
                return false;
            }
            return block(c, v, 8, read_1, 10, true, 0x1e820b0, operation_failure);
        }
        bool tagged_groups(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool expanded_group = v.size == expanded_tagged_group_size;
            const auto read_row = [expanded_group](Context &source, View row, diagnostics::Failure &failure) {
                return tagged_row(source, row, expanded_group, failure);
            };
            return block(c,
                v,
                0,
                3,
                16,
                true,
                0x1e8ba80,
                operation_failure,
                [&](Context &source, View rows, diagnostics::Failure &failure) {
                    return signed_block(source, rows, 0, 8, 32, true, 0x1e845b0, failure, read_row);
                });
        }
        bool component(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, 24, read_1, operation_failure, 0x1e80080)) {
                return false;
            }
            std::int32_t read_2;
            if (!c.field<std::int32_t>(v, 96, read_2, operation_failure, 0x1e80080)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            std::uint8_t count;
            if (!c.field<std::uint8_t>(v, 79, count, operation_failure, 0x1e80080)) {
                return false;
            }
            if (a < 0 || b < 0) {
                operation_failure = c.failure(0x1e80080,
                    24,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_field_array_count"));
                return false;
            }
            if (!block(c,
                    v,
                    0,
                    1,
                    112,
                    true,
                    0x1e80080,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return signed_block(c, row, 32, 40, 16, true, 0x1e80310, operation_failure);
            })) {
                return false;
            }

            if (!auxiliary::deferred_array(c,
                    v,
                    8,
                    true,
                    0x1e80080,
                    [a](Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                        // 0x1d31e6a 与 0x20d543d 每组读取 48 字节，组内描述符表仍用原尺寸。
                        const auto count = static_cast<std::size_t>(a);
                        const std::size_t stride =
                            count && source.alternative(WireLayout::particle_tagged_group48) ? expanded_tagged_group_size : 32;
                        extent = {count, stride};
                        return true;
                    },
                    tagged_groups,
                    operation_failure)) {
                return false;
            }

            if (!block(c, v, 80, count, 10, true, 0x1e80080, operation_failure)) {
                return false;
            }

            return block(c, v, 88, b, 4, false, 0x1e80080, operation_failure);
        }
        bool blob(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t kind;
            if (!c.field<std::uint8_t>(v, 16, kind, operation_failure, 0x1eb4b20)) {
                return false;
            }
            std::uint64_t n;
            if (!c.field<std::uint64_t>(v, 8, n, operation_failure, 0x1eb4b20)) {
                return false;
            }
            if (kind == 1 || kind == 2) {
                if (!block(c, v, 0, n, kind == 2 ? 32 : 16, false, 0x1eb4b20, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool keyed_arrays(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1eb5440)) {
                return false;
            }
            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(v, 26, read_2, operation_failure, 0x1eb5440)) {
                return false;
            }
            std::uint16_t read_3;
            if (!c.field<std::uint16_t>(v, 28, read_3, operation_failure, 0x1eb5440)) {
                return false;
            }
            const auto a = read_1, b = read_2, n = read_3;
            if (!block(c, v, 0, a, 4, false, 0x1eb5440, operation_failure)) {
                return false;
            }

            if (!block(c,
                    v,
                    8,
                    b,
                    8,
                    false,
                    0x1eb5440,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1e07a10, operation_failure);
            })) {
                return false;
            }

            return block(c,
                v,
                16,
                n,
                8,
                false,
                0x1eb5440,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return block(c, row, 0, 1, 24, false, 0x1eb4c80, operation_failure, blob);
            });
        }
        bool complex_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, 32, read_1, operation_failure, 0x1eb50c0)) {
                return false;
            }
            if (!keyed_arrays(c, read_1, operation_failure)) {
                return false;
            }

            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(v, 48, read_2, operation_failure, 0x1eb50c0)) {
                return false;
            }
            std::uint16_t read_3;
            if (!c.field<std::uint16_t>(v, 50, read_3, operation_failure, 0x1eb50c0)) {
                return false;
            }
            const auto a = read_2, b = read_3;
            if (!block(c, v, 32, a, 4, false, 0x1eb50c0, operation_failure)) {
                return false;
            }

            if (!block(c, v, 40, b, 2, false, 0x1eb50c0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View row;
            if (!c.subview(v, 64, 24, row, operation_failure, 0x1e8c2b0)) {
                return false;
            }
            std::uint8_t read_4;
            if (!c.field<std::uint8_t>(row, 16, read_4, operation_failure, 0x1eb5240)) {
                return false;
            }
            std::uint8_t read_5;
            if (!c.field<std::uint8_t>(row, 17, read_5, operation_failure, 0x1eb5240)) {
                return false;
            }
            const auto n = read_4, m = read_5;
            if (!block(c, row, 0, n, 4, false, 0x1eb5240, operation_failure)) {
                return false;
            }

            return block(c, row, 8, m, 4, false, 0x1eb5240, operation_failure);
        }
        bool tail(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 32, read_1, operation_failure, 0x1e8c2b0)) {
                return false;
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 33, read_2, operation_failure, 0x1e8c2b0)) {
                return false;
            }
            std::uint8_t read_3;
            if (!c.field<std::uint8_t>(v, 36, read_3, operation_failure, 0x1e8c2b0)) {
                return false;
            }
            const auto a = read_1, b = read_2, n = read_3;
            if (!block(c, v, 0, a, 2, false, 0x1e8c2b0, operation_failure)) {
                return false;
            }

            if (!block(c, v, 8, b, 2, false, 0x1e8c2b0, operation_failure)) {
                return false;
            }

            if (!block(c, v, 16, a, 2, false, 0x1e8c2b0, operation_failure)) {
                return false;
            }

            if (!block(c, v, 24, b, 2, false, 0x1e8c2b0, operation_failure)) {
                return false;
            }

            return block(c, v, 40, n, 96, false, 0x1e8c2b0, operation_failure, complex_row);
        }
    } // namespace
    bool walk_particles(Context &ctx, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(128, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::int32_t n;
            if (!c.field<std::int32_t>(header, 20, n, operation_failure, 0x1e8be30)) {
                return false;
            }
            std::uint16_t strings;
            if (!c.field<std::uint16_t>(header, 62, strings, operation_failure, 0x1e8be30)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(0x1e8be30,
                    20,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_component_array_count"));
                return false;
            }
            if (!block(c, header, 8, n, 112, true, 0x1e8be30, operation_failure, component)) {
                return false;
            }

            if (!block(c,
                    header,
                    64,
                    strings,
                    4,
                    true,
                    0x1e8be30,
                    operation_failure,
                    [](Context &c, View, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.physical<std::uint32_t>(read_1, operation_failure, 0x24da830)) {
                    return false;
                }
                static_cast<void>(read_1);
                return true;
            })) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(header, 80, 48, read_1, operation_failure, 0x1e8be30)) {
                return false;
            }
            return tail(c, read_1, operation_failure);
        }, operation_failure);
    }
    bool walk_physics_debug_data(Context &ctx, diagnostics::Failure &operation_failure) {
        // MP 01CF50C0/01CF8200、SP 01E395C0/01E3C700 均按相同顺序读取本地缓冲。
        constexpr std::uint32_t root_rva = 0x1e395c0;
        std::pair<View, bool> root_read;
        if (!ctx.read(136, root_read, operation_failure, root_rva)) {
            return false;
        }
        const auto [root, recurse] = root_read;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &stream, diagnostics::Failure &failure) {
            for (std::size_t count_offset = 0x38; count_offset <= 0x78; count_offset += 16) {
                if (!unsigned_block(stream,
                        root,
                        count_offset + 8,
                        count_offset,
                        40,
                        false,
                        root_rva,
                        failure,
                        [](Context &row_stream, View row, diagnostics::Failure &failure) {
                    constexpr std::uint32_t row_rva = 0x1e3c700;
                    return unsigned_block(row_stream, row, 0x00, 0x10, 12, false, row_rva, failure) &&
                        unsigned_block(row_stream, row, 0x08, 0x14, 2, false, row_rva, failure) &&
                        unsigned_block(row_stream, row, 0x20, 0x18, 4, false, row_rva, failure);
                })) {
                    return false;
                }
            }
            return true;
        }, operation_failure);
    }

    bool walk_physics_asset(Context &ctx, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(120, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (diagnostics::Failure validation_failure;
            !ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!unsigned_block(c, v, 8, 48, 1, false, 0x1e8eb70, operation_failure)) {
                return false;
            }

            if (!signed_block(c, v, 16, 56, 8, false, 0x1e8eb70, operation_failure)) {
                return false;
            }

            if (!signed_block(c, v, 24, 52, 1, false, 0x1e8eb70, operation_failure)) {
                return false;
            }

            if (!signed_block(c, v, 32, 52, 4, false, 0x1e8eb70, operation_failure)) {
                return false;
            }

            for (std::size_t i = 0; i < 4; ++i) {
                std::int8_t n;
                if (!c.field<std::int8_t>(v, 104 + i, n, operation_failure, 0x1e8eb70)) {
                    return false;
                }
                if (n < 0) {
                    operation_failure = c.failure(0x1e8eb70,
                        104 + i,
                        "invalid_input",
                        qcodex::localization::message("message.particles.negative_signed_pointer_array_count"));
                    return false;
                }
                if (!block(c,
                        v,
                        64 + i * 8,
                        n,
                        8,
                        false,
                        0x1e8eb70,
                        operation_failure,
                        [i](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, i & 1 ? 1 : 0, i & 1 ? 0x1e92f20 : 0x1e921b0, operation_failure);
                })) {
                    return false;
                }
            }
            if (!signed_block(c,
                    v,
                    96,
                    108,
                    32,
                    false,
                    0x1e8eb70,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!signed_block(c,
                        row,
                        8,
                        0,
                        8,
                        false,
                        0x1e8f300,
                        operation_failure,
                        [](Context &c, View slot, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(slot, 0, 58, 0x1df1a50, operation_failure);
                })) {
                    return false;
                }

                if (!c.asset_pointer(row, 16, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(row, 24, 58, 0x1df1a50, operation_failure);
            })) {
                return false;
            }
            return block(c,
                v,
                40,
                1,
                48,
                false,
                0x1e8eb70,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!unsigned_block(c, row, 16, 0, 32, false, 0x1dd80f0, operation_failure)) {
                    return false;
                }

                if (!unsigned_block(c, row, 24, 0, 12, false, 0x1dd80f0, operation_failure)) {
                    return false;
                }

                if (!unsigned_block(c, row, 32, 4, 4, false, 0x1dd80f0, operation_failure)) {
                    return false;
                }

                return unsigned_block(c, row, 40, 8, 12, false, 0x1dd80f0, operation_failure);
            });
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
