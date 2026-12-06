#include <qcodex/localization/message.hpp>
// Physical material/provider tables, independent of preview and scene state.
#include "zone.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            bool wide = false) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, slot, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            std::uint64_t n;
            if (![&](std::uint64_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                if (wide) {
                    std::uint64_t value;
                    if (!c.field<std::uint64_t>(v, at, value, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = value;
                    return true;
                }
                std::uint32_t value;
                if (!c.field<std::uint32_t>(v, at, value, operation_failure, rva)) {
                    return false;
                }
                operation_output = value;
                return true;
            }(n, operation_failure)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, slot, n, stride, gate, rva, child, false, validation, operation_failure);
        }
        bool data(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, 32, read_1, operation_failure, rva)) {
                return false;
            }
            return read_feature_data_array(c, read_1, operation_failure);
        }
        bool script(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 0, read_1, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_1);
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, 0)) {
                return false;
            }
            static_cast<void>(read_2);
            return true;
        }
        bool table409(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c,
                v,
                16,
                8,
                16,
                false,
                0x1e66500,
                operation_failure,
                [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 8, 409, 0x1e27b10, operation_failure);
            },
                true);
        }
        bool table72(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    16,
                    72,
                    false,
                    0x1e7ac80,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(c, v, 0, 0x1e7b6d0, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(v, 8, 14, 0x1dc1680, operation_failure);
            })) {
                return false;
            }

            return counted(c, v, 8, 20, 32, false, 0x1e7ac80, operation_failure);
        }
        constexpr std::size_t slots277[] = {
            // Literal ordered 129 calls from static_slots::ASSET14_277.
            0x8,
            0x10,
            0x18,
            0x20,
            0x28,
            0x30,
            0x38,
            0x40,
            0x48,
            0x50,
            0x58,
            0x60,
            0x68,
            0x70,
            0x78,
            0x80,
            0x88,
            0x90,
            0x98,
            0xa0,
            0xa8,
            0xb0,
            0xb8,
            0xc0,
            0xc8,
            0xd0,
            0xd8,
            0xe0,
            0xe8,
            0xf0,
            0xf8,
            0x100,
            0x108,
            0x110,
            0x118,
            0x120,
            0x128,
            0x130,
            0x138,
            0x140,
            0x148,
            0x150,
            0x158,
            0x160,
            0x168,
            0x180,
            0x198,
            0x1a0,
            0x1b0,
            0x1b8,
            0x1c0,
            0x1c8,
            0x1d0,
            0x1d8,
            0x1e0,
            0x1e8,
            0x1f0,
            0x1f8,
            0x200,
            0x208,
            0x210,
            0x218,
            0x220,
            0x228,
            0x230,
            0x238,
            0x240,
            0x248,
            0x250,
            0x258,
            0x260,
            0x268,
            0x270,
            0x278,
            0x280,
            0x288,
            0x290,
            0x298,
            0x2a0,
            0x2a8,
            0x2b0,
            0x2b8,
            0x2c0,
            0x2c8,
            0x2d0,
            0x2d8,
            0x2e0,
            0x2e8,
            0x2f0,
            0x2f8,
            0x300,
            0x308,
            0x310,
            0x318,
            0x320,
            0x328,
            0x330,
            0x338,
            0x340,
            0x348,
            0x350,
            0x358,
            0x360,
            0x368,
            0x370,
            0x378,
            0x380,
            0x388,
            0x390,
            0x398,
            0x3a0,
            0x3a8,
            0x3b0,
            0x3b8,
            0x3c0,
            0x3c8,
            0x3d0,
            0x3d8,
            0x3e0,
            0x3e8,
            0x3f0,
            0x3f8,
            0x400,
            0x408,
            0x410,
            0x418,
            0x420,
            0x428,
            0x430};
        constexpr std::size_t slots277_current[] = {0x8,
            0x10,
            0x18,
            0x20,
            0x28,
            0x30,
            0x38,
            0x40,
            0x48,
            0x50,
            0x58,
            0x60,
            0x68,
            0x70,
            0x78,
            0x80,
            0x88,
            0x90,
            0x98,
            0xa0,
            0xa8,
            0xb0,
            0xb8,
            0xc0,
            0xc8,
            0xd0,
            0xd8,
            0xe0,
            0xe8,
            0xf0,
            0xf8,
            0x100,
            0x108,
            0x110,
            0x118,
            0x120,
            0x128,
            0x130,
            0x138,
            0x140,
            0x148,
            0x150,
            0x158,
            0x160,
            0x168,
            0x170,
            0x178,
            0x180,
            0x198,
            0x1b0,
            0x1b8,
            0x1c8,
            0x1d0,
            0x1d8,
            0x1e0,
            0x1e8,
            0x1f0,
            0x1f8,
            0x200,
            0x208,
            0x210,
            0x218,
            0x220,
            0x228,
            0x230,
            0x238,
            0x240,
            0x248,
            0x250,
            0x258,
            0x260,
            0x268,
            0x270,
            0x278,
            0x280,
            0x288,
            0x290,
            0x298,
            0x2a0,
            0x2a8,
            0x2b0,
            0x2b8,
            0x2c0,
            0x2c8,
            0x2d0,
            0x2d8,
            0x2e0,
            0x2e8,
            0x2f0,
            0x2f8,
            0x300,
            0x308,
            0x310,
            0x318,
            0x320,
            0x328,
            0x330,
            0x338,
            0x340,
            0x348,
            0x350,
            0x358,
            0x360,
            0x368,
            0x370,
            0x378,
            0x380,
            0x388,
            0x390,
            0x398,
            0x3a0,
            0x3a8,
            0x3b0,
            0x3b8,
            0x3c0,
            0x3c8,
            0x3d0,
            0x3d8,
            0x3e0,
            0x3e8,
            0x3f0,
            0x3f8,
            0x400,
            0x408,
            0x410,
            0x418,
            0x420,
            0x428,
            0x430,
            0x438,
            0x440,
            0x448,
            0x450,
            0x458};
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{299, 248},
            {277, 1176},
            {168, 80},
            {172, 240},
            {163, 96},
            {296, 40},
            {175, 40},
            {174, 88},
            {400, 32},
            {221, 136},
            {220, 24},
            {269, 64}};
    } // namespace
    bool material_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_material_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.material-inputs.material_input_reader_has_not_been_migrated"));
            return false;
        }
        // The two compass flags encode the four verified roots. The 1256-byte
        // root adds an image at 0x470 and moves the feature array to 0x4c8.
        const bool extended_compass = kind == 277 && c.alternative(WireLayout::compass_root1232);
        const auto compass_size = kind == 277
            ? (extended_compass ? (c.alternative(WireLayout::compass) ? 1256u : 1232u)
                                : (c.alternative(WireLayout::compass) ? 1216u : 1176u))
            : 0u;
        const auto size = kind == 172 && c.alternative(WireLayout::mapinfo_root264) ? 264
            : kind == 172 && c.alternative(WireLayout::mapinfo_root256)            ? 256
            : kind == 277                                                       ? compass_size
            : kind == 269 && c.alternative(WireLayout::xanimset_parameters)         ? 72
                                                                                    : it->size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 299: {
                for (const auto at : {8, 16, 24, 32, 40, 48}) {
                    if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {96, 104, 112, 120, 128}) {
                    if (!string_field(c, v, at, 0x1ee2b30, operation_failure)) {
                        return false;
                    }
                }
                if (!data(c, v, 216, 0x1ee2b30, operation_failure)) {
                    return false;
                }

                break;
            }
            case 277: {
                if (v.size >= 1216) {
                    for (const auto at : slots277_current) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        if (!c.asset_pointer(v, at, 14, 0x1e29540, operation_failure)) {
                            return false;
                        }
                    }
                    // 当前来源保留同一五个非图像洞，并在尾部增加两个图像引用。
                    if (v.size >= 1232) {
                        for (const auto at : {0x460, 0x468}) {
                            if (!c.asset_pointer(v, at, 14, 0x1e29540, operation_failure)) {
                                return false;
                            }
                        }
                    }
                    if (v.size == 1256 && !c.asset_pointer(v, 0x470, 14, 0x1e29540, operation_failure)) {
                        return false;
                    }
                } else {
                    for (const auto at : slots277) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                            return false;
                        }
                    }
                }
                if (!data(c, v, v.size - 32, 0x1e72a70, operation_failure)) {
                    return false;
                }

                break;
            }
            case 168: {
                for (const auto at : {24, 40, 48, 64, 72}) {
                    if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 172: {
                for (const auto at : {8, 16, 24, 32, 40, 48}) {
                    if (!string_field(c, v, at, 0x1e65fd0, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 56, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 64, 0x1e65fd0, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 72, 0x1e65fd0, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 160, 24, read_2, operation_failure, 0x1e65fd0)) {
                    return false;
                }
                if (!table409(c, read_2, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 192, 184, 24, false, 0x1e65fd0, operation_failure, table409, true)) {
                    return false;
                }

                if (!data(c, v, 200, 0x1e65fd0, operation_failure)) {
                    return false;
                }

                if (v.size == 264 && !string_field(c, v, 0x100, 0x20bfe90, operation_failure)) {
                    return false;
                }

                break;
            }
            case 163: {
                if (!data(c, v, 8, 0x1e7a9d0, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 40, 0x1e7a9d0, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 56, 48, 32, false, 0x1e7a9d0, operation_failure, table72)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!c.subview(v, 64, 32, read_4, operation_failure, 0x1e7a9d0)) {
                    return false;
                }
                if (!table72(c, read_4, operation_failure)) {
                    return false;
                }

                break;
            }
            case 296: {
                if (!counted(c, v, 8, 32, 8, true, 0x1e569f0, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 16, 32, 8, true, 0x1e569f0, operation_failure)) {
                    return false;
                }

                if (!counted(c, v, 24, 32, 4, true, 0x1e569f0, operation_failure, script)) {
                    return false;
                }

                break;
            }
            case 175: {
                if (!string_field(c, v, 8, 0x1dcd770, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 16, 0x1dcd770, operation_failure)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        24,
                        32,
                        8,
                        true,
                        0x1dcd770,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 174, 0x1dcd050, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 174: {
                if (!string_field(c, v, 24, 0x1dcd2b0, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 40, 0x1dcd2b0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                break;
            }
            case 400: {
                if (!c.asset_pointer(v, 8, 133, 0x1e7ce00, operation_failure)) {
                    return false;
                }

                break;
            }
            case 221: {
                for (const auto [at, k, rva] : {std::tuple{8, 189, 0x1e68b60},
                         std::tuple{16, 189, 0x1e68b60},
                         std::tuple{24, 189, 0x1e68b60},
                         std::tuple{32, 218, 0x1e68dc0},
                         std::tuple{40, 189, 0x1e68b60},
                         std::tuple{48, 218, 0x1e68dc0},
                         std::tuple{56, 189, 0x1e68b60},
                         std::tuple{64, 219, 0x1e69020},
                         std::tuple{72, 189, 0x1e68b60},
                         std::tuple{80, 248, 0x1e69280},
                         std::tuple{88, 189, 0x1e68b60},
                         std::tuple{96, 247, 0x1e694e0},
                         std::tuple{104, 189, 0x1e68b60},
                         std::tuple{112, 220, 0x1e69740}}) {
                    if (!c.asset_pointer(v, at, k, rva, operation_failure)) {
                        return false;
                    }
                }

                std::uint64_t reference_array_token_128;
                if (!c.field<std::uint64_t>(v, 128, reference_array_token_128, operation_failure, 0x1e68900)) {
                    return false;
                }
                if (reference_array_token_128) {
                    std::uint8_t read_7;
                    if (!c.field<std::uint8_t>(v, 120, read_7, operation_failure, 0x1e68900)) {
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                    if (!reference_array(c,
                            v,
                            128,
                            read_7,
                            2,
                            true,
                            0x1e68900,
                            {},
                            false,
                            operation_checked_value,
                            operation_failure)) {
                        return false;
                    }
                }

                break;
            }
            case 220: {
                if (!counted(c,
                        v,
                        16,
                        8,
                        16,
                        false,
                        0x1e6a260,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 8, 113, 0x1df9d40, operation_failure);
                },
                        true)) {
                    return false;
                }

                break;
            }
            case 269: {
                if (!c.asset_pointer(v, 24, 339, 0x1ebf030, operation_failure)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        v.size == 72 ? 64 : 56,
                        v.size == 72 ? 56 : 48,
                        v.size == 72 ? 56 : 48,
                        false,
                        0x1f9aed0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!script(c, v, operation_failure)) {
                        return false;
                    }

                    return c.asset_pointer(v, 24, 339, 0x1ebf030, operation_failure);
                })) {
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
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
