#include <qcodex/localization/message.hpp>
// Literal settings/composite input calls from the frozen feature load chain.
#include "zone.hpp"
#include "field_arrays.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using field_arrays::Count;
        using field_arrays::field_array;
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

            Count read_2;
            if (!c.field<Count>(v, at, read_2, operation_failure, rva)) {
                return false;
            }
            const auto n = static_cast<std::size_t>(read_2);
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, slot, n, stride, gate, rva, child, false, validation, operation_failure);
        }
        bool script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure, std::uint32_t rva) {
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
        bool script_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            return script(c, v, 0, operation_failure, 0x24da830);
        }
        bool data(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, 32, read_1, operation_failure, rva)) {
                return false;
            }
            c.observe_embedded(v, read_1, "data_descriptor");
            return read_feature_data_array(c, read_1, operation_failure);
        }
        bool asset58(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, 0, 58, 0x1df1a50, operation_failure);
        }
        bool model0(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, 0, 8, 0x1ddf480, operation_failure);
        }
        bool smoke_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted<std::int32_t>(c, v, 8, 0, 4, false, 0x1e54f10, operation_failure)) {
                return false;
            }

            return counted<std::int32_t>(c, v, 16, 0, 8, false, 0x1e54f10, operation_failure, asset58);
        }
        bool descriptor134(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, 8, false, 0x1e99ac0, operation_failure)) {
                return false;
            }

            return counted(c, v, 24, 16, 8, false, 0x1e99ac0, operation_failure);
        }
        /// @brief 读取已经预载的 40 B 描述。未闭合的后处理分支由新接入根明确停报。
        bool buffer_descriptor(Context &c, View v, bool check_post, diagnostics::Failure &operation_failure) {
            std::uint32_t flags;
            if (!c.field<std::uint32_t>(v, 32, flags, operation_failure, 0x1e2d0c0)) {
                return false;
            }
            const auto mode = flags & 0xc0;
            if (mode == 0 || mode == 0x80) {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                if (!reference_array(c,
                        v,
                        8,
                        1,
                        (flags >> 5) & 0xfffffff0u,
                        false,
                        0x1e2d0c0,
                        {},
                        true,
                        operation_checked_value,
                        operation_failure)) {
                    return false;
                }
            }
            std::uint32_t bytes;
            if (!c.field<std::uint32_t>(v, 0, bytes, operation_failure, 0x1ed8900)) {
                return false;
            }
            std::int32_t active;
            if (!c.field<std::int32_t>(v, 4, active, operation_failure, 0x1ed8900)) {
                return false;
            }
            const auto body = [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
                return reference_array(c,
                    v,
                    16,
                    1,
                    active < 0 ? bytes : 0,
                    false,
                    0x1ed8900,
                    {},
                    true,
                    operation_checked_value,
                    operation_failure);
            };
            if (active < 0 && (flags & 1)) {
                if (!c.with_stream(1, body, operation_failure)) {
                    return false;
                }
                if (check_post) {
                    std::uint64_t owner;
                    if (!c.field<std::uint64_t>(v, 16, owner, operation_failure, 0x1ed8900)) {
                        return false;
                    }
                    if (owner) {
                        operation_failure = c.failure(0x1ed8900,
                            16,
                            "unsupported_layout",
                            "Serialized extent after the stream 1 buffer post-processing call has not been verified");
                        return false;
                    }
                }
                return true;
            }
            return body(c, operation_failure);
        }

        bool composite_buffer(Context &c, View row, diagnostics::Failure &failure) {
            View descriptor;
            return c.subview(row, 32, 40, descriptor, failure, 0x1f25540) &&
                buffer_descriptor(c, descriptor, false, failure);
        }

        bool embedded_buffer(Context &c, View row, std::size_t at, diagnostics::Failure &failure) {
            View descriptor;
            if (!c.subview(row, at, 40, descriptor, failure, 0x1dd0f40)) {
                return false;
            }
            c.observe_embedded(row, descriptor, "buffer_descriptor");
            return buffer_descriptor(c, descriptor, true, failure);
        }

        /// @brief 两侧确认的 24 B 根间接引用 112 B 记录，子计数与根计数各自读取。
        bool ml_deformer(Context &c, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e1a5b0;
            return field_array(c,
                root,
                8,
                Count::U16(20),
                8,
                false,
                reader,
                failure,
                [](Context &source, View slot, diagnostics::Failure &issue) {
                return field_array(source,
                    slot,
                    0,
                    Count::Fixed(1),
                    112,
                    false,
                    0x1e1a8b0,
                    issue,
                    [](Context &source, View row, diagnostics::Failure &issue) {
                    return field_array(source, row, 16, Count::U32(8), 24, false, 0x1e1a8b0, issue, {}, 4) &&
                        embedded_buffer(source, row, 72, issue);
                },
                    8);
            },
                8);
        }

        /// @brief 两侧确认的类型 240 槽、内嵌描述和四组有独立计数字段的载荷。
        bool ml_deformer_binding(Context &c, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e19c70;
            return c.asset_pointer(root, 8, 240, 0x1e19fd0, failure) &&
                field_array(c, root, 24, Count::U32(16), 72, false, reader, failure, {}, 4) &&
                field_array(c,
                    root,
                    32,
                    Count::U16(104),
                    8,
                    false,
                    reader,
                    failure,
                    [](Context &source, View slot, diagnostics::Failure &issue) {
                return field_array(source, slot, 0, Count::Fixed(1), 12, false, 0x1e1a350, issue, {}, 4);
            },
                    8) &&
                embedded_buffer(c, root, 40, failure) &&
                field_array(c, root, 80, Count::U16(106), 2, false, reader, failure, {}, 2) &&
                field_array(c, root, 88, Count::U16(108), 8, false, reader, failure, {}, 8) &&
                field_array(c, root, 96, Count::U16(110), 8, false, reader, failure, {}, 8);
        }
        bool composite114(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 8, 0x1f25540, operation_failure)) {
                return false;
            }

            if (!counted<std::uint16_t>(c,
                    v,
                    16,
                    52,
                    64,
                    false,
                    0x1f25540,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 56, 8, 0x1ddf480, operation_failure);
            })) {
                return false;
            }

            if (!counted<std::uint16_t>(c, v, 24, 50, 56, false, 0x1f25540, operation_failure, model0)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            if (!reference_array(c,
                    v,
                    32,
                    10,
                    64,
                    true,
                    0x1f25540,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 56, 114, 0x1ea3f90, operation_failure);
            },
                    false,
                    operation_checked_value,
                    operation_failure)) {
                return false;
            }

            return counted<std::uint16_t>(c, v, 40, 48, 72, true, 0x1f25540, operation_failure, composite_buffer);
        }
        bool variant177(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 8, 177, 0x1eb30e0, operation_failure)) {
                return false;
            }

            if (!counted(c, v, 16, 68, 8, false, 0x1eb3340, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    v,
                    24,
                    68,
                    16,
                    false,
                    0x1eb3340,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(c, v, 0, 0x1eb3920, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(v, 8, 58, 0x1df1a50, operation_failure);
            })) {
                return false;
            }

            for (const auto [slot, at] : {std::pair{32, 72}, std::pair{40, 72}, std::pair{48, 76}}) {
                if (!counted(c, v, slot, at, 8, false, 0x1eb3340, operation_failure)) {
                    return false;
                }
            }
            return counted(c, v, 56, 76, 8, false, 0x1eb3340, operation_failure, model0);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{173, 24},
            {278, 240},
            {289, 512},
            {109, 3592},
            {185, 376},
            {238, 56},
            {240, 24},
            {241, 112},
            {298, 976},
            {244, 128},
            {245, 24},
            {210, 72},
            {113, 1272},
            {114, 56},
            {177, 88},
            {225, 248},
            {254, 64},
            {68, 320},
            {77, 168},
            {122, 48},
            {134, 320},
            {288, 120},
            {382, 64},
            {399, 240}};
    } // namespace
    bool feature_settings_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_feature_settings(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message(
                    "message.feature-settings.feature_settings_reader_has_not_been_migrated"));
            return false;
        }
        const bool game_mode_root384 = kind == 185 && c.alternative(WireLayout::game_mode_root384);
        const bool game_mode_root392 = kind == 185 && !game_mode_root384 && c.alternative(WireLayout::game_mode_root392);
        const bool extended_ragdoll = kind == 134 && c.alternative(WireLayout::ragdoll);
        const bool extended_deployable = kind == 288 && c.alternative(WireLayout::deployable_weapon_config);
        const bool extended_shockwave = kind == 278 && c.alternative(WireLayout::shockwave_tail);
        const bool extended_wearable = kind == 399 && c.alternative(WireLayout::weapon_wearable_tail);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(game_mode_root392                           ? 392
                    : game_mode_root384                         ? 384
                    : extended_ragdoll                          ? 432
                    : (extended_shockwave || extended_wearable) ? 256
                    : extended_deployable                       ? 128
                                                                : it->size,
                read_1,
                operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (diagnostics::Failure validation_failure;
            !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 240:
                return ml_deformer(c, v, operation_failure);
            case 241:
                return ml_deformer_binding(c, v, operation_failure);
            case 382:
                return embedded_buffer(c, v, 24, operation_failure);
            case 173: {
                if (!counted(c,
                        v,
                        16,
                        8,
                        8,
                        false,
                        0x1e66de0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 172, 0x1e65d70, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 278: {
                const std::size_t shift = v.size == 256 ? 16 : 0;
                if (!c.asset_pointer(v, 8, 85, 0x1ddb5c0, operation_failure)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        16,
                        236 + shift,
                        128,
                        false,
                        0x1f2ac70,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    // Native enum 418 names shock; its stable semantic provider kind is
                    // 410.
                    if (!c.asset_pointer(v, 8, 410, 0x1f29fc0, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 16, 85, 0x1e434e0, operation_failure)) {
                        return false;
                    }

                    return c.asset_pointer(v, 48, 318, 0x1e67cf0, operation_failure);
                })) {
                    return false;
                }

                if (!counted(c, v, 24, 40, 8, false, 0x1eb7610, operation_failure, asset58)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 112 + shift, 318, 0x1e67cf0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 208 + shift, 136, 0x1e411b0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 289: {
                if (!c.asset_pointer(v, 8, 266, 0x1dcf8c0, operation_failure)) {
                    return false;
                }

                for (std::size_t at = 60; at < 220; at += 16) {
                    if (!script(c, v, at, operation_failure, 0x1dcf440)) {
                        return false;
                    }
                }
                if (!counted<std::int32_t>(c, v, 224, 232, 8, false, 0x1dcf440, operation_failure, script_row)) {
                    return false;
                }

                if (!counted<std::int32_t>(c, v, 240, 248, 16, false, 0x1dcf440, operation_failure, script_row)) {
                    return false;
                }

                if (!script(c, v, 404, operation_failure, 0x1dcf440)) {
                    return false;
                }

                for (std::size_t at = 416; at < 512; at += 4) {
                    if (!script(c, v, at, operation_failure, 0x1dcf440)) {
                        return false;
                    }
                }
                break;
            }
            case 109: {
                for (std::size_t at = 3080; at < 3592; at += 8) {
                    if (!c.asset_pointer(v, at, 341, 0x1df7860, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 185: {
                // 0x1cd0120 的 0x188 字节布局沿用 384 字节布局的中段引用位置。
                const std::size_t shift = game_mode_root384 || game_mode_root392 ? 8 : 0;
                for (const auto [at, k, rva] : {std::tuple{32, 109, 0x1df7410},
                         std::tuple{40, 253, 0x1e25140},
                         std::tuple{48, 338, 0x1e050b0},
                         std::tuple{56, 155, 0x1e253a0},
                         std::tuple{64, 173, 0x1e25600}}) {
                    if (!c.asset_pointer(v, at + shift, k, rva, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {72, 80, 88, 96, 104}) {
                    if (!string_field(c, v, at + shift, 0x1e24d10, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {152, 160, 176, 192}) {
                    if (!c.asset_pointer(v, at + shift, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
                if (!string_field(c, v, 288 + shift, 0x1e24d10, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, game_mode_root392 ? 0x178 : 360 + shift, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 238: {
                for (const auto [slot, at] : {std::pair{16, 8}, std::pair{32, 24}}) {
                    if (!counted<std::int32_t>(c,
                            v,
                            slot,
                            at,
                            8,
                            true,
                            0x1ecc0e0,
                            operation_failure,
                            [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                        return c.asset_pointer(v, 0, 110, 0x1dc3710, operation_failure);
                    })) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 48, 110, 0x1dc3710, operation_failure)) {
                    return false;
                }

                break;
            }
            case 298: {
                for (const auto at : {16, 24, 32, 48, 56, 72, 80, 96, 104}) {
                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 112, 160, read_2, operation_failure, 0x1ef5380)) {
                    return false;
                }
                if (!smoke_descriptor(c, read_2, operation_failure)) {
                    return false;
                }

                for (const auto at : {272, 280, 320, 328, 368, 376, 416, 424}) {
                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 464, 193, 0x1ddf750, operation_failure)) {
                    return false;
                }

                for (const auto at : {520, 536, 552, 560, 624, 656, 688, 712, 752, 904, 952}) {
                    if (!c.asset_pointer(v, at, 136, 0x1dd94d0, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 244: {
                if (!c.asset_pointer(v, 24, 54, 0x1dccd90, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 54, 0x1dccd90, operation_failure)) {
                    return false;
                }

                break;
            }
            case 245: {
                if (!c.asset_pointer(v, 8, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                break;
            }
            case 210: {
                if (!counted<std::uint64_t>(c,
                        v,
                        32,
                        24,
                        8,
                        false,
                        0x1e7dc80,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 211, 0x1e7d170, operation_failure);
                })) {
                    return false;
                }

                if (!data(c, v, 40, 0x1e7dc80, operation_failure)) {
                    return false;
                }

                break;
            }
            case 113: {
                if (!script(c, v, 320, operation_failure, 0x1df9fa0)) {
                    return false;
                }

                for (std::size_t at = 8; at < 296; at += 8) {
                    if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 304, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 312, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 296, 221, 0x1dfa380, operation_failure)) {
                    return false;
                }

                break;
            }
            case 114: {
                if (!composite114(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 177: {
                if (!variant177(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 225: {
                if (!script(c, v, 208, operation_failure, 0x1ef1a20)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View u;
                if (!c.subview(v, 64, 144, u, operation_failure, 0x1ef1cb0)) {
                    return false;
                }
                for (const auto at : {0, 8, 16, 48, 56, 64, 96, 104, 112}) {
                    if (!c.asset_pointer(u, at, 99, 0x1ead580, operation_failure)) {
                        return false;
                    }
                }
                // Preserve the repeated source calls, including native-address revisit
                // diagnostics; they are not an opportunity to deduplicate pointers.

                std::uint8_t field_56_selector;
                if (!c.field<std::uint8_t>(v, 56, field_56_selector, operation_failure, 0x1ef1cb0)) {
                    return false;
                }
                if (field_56_selector == 0) {
                    for (const auto at : {0, 8, 16}) {
                        if (!c.asset_pointer(u, at, 99, 0x1ead580, operation_failure)) {
                            return false;
                        }
                    }
                }

                if (!c.asset_pointer(v, 16, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 48, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 254: {
                for (const auto [at, k, rva] : {std::tuple{8, 114, 0x1ea3f90},
                         std::tuple{16, 177, 0x1eb30e0},
                         std::tuple{24, 250, 0x1ee94a0},
                         std::tuple{32, 110, 0x1dc3710},
                         std::tuple{40, 2, 0x1e214d0},
                         std::tuple{48, 58, 0x1df1a50},
                         std::tuple{56, 14, 0x1dc1680}}) {
                    if (!c.asset_pointer(v, at, k, rva, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 68: {
                for (std::size_t at = 16; at < 96; at += 8) {
                    if (!c.asset_pointer(v, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }
                if (!c.asset_pointer(v, 200, 68, 0x1dda930, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 216, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                break;
            }
            case 77: {
                if (!c.asset_pointer(v, 8, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 24, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 122: {
                if (!c.asset_pointer(v, 8, 8, 0x1e47990, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 8, 0x1e47990, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 24, 54, 0x1e35090, operation_failure)) {
                    return false;
                }

                break;
            }
            case 134: {
                // Both wire roots retain the same descriptor and child order. The
                // larger root moves this closure by 72 bytes, with a raw tail after it.
                const std::size_t shift = extended_ragdoll ? 72 : 0;
                const auto rva = extended_ragdoll ? 0x1f0b2f0u : 0x1e99870u;
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!c.subview(v, 240 + shift, 32, read_6, operation_failure, rva)) {
                    return false;
                }
                if (!descriptor134(c, read_6, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 272 + shift, 2, 0x1e214d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 280 + shift, 2, 0x1e214d0, operation_failure)) {
                    return false;
                }

                if (!counted<std::uint8_t>(c, v, 296 + shift, 288 + shift, 8, false, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 288: {
                if (!c.asset_pointer(
                        v, v.size == 128 ? 72 : 64, 58, v.size == 128 ? 0x1e5afe0 : 0x1df1a50, operation_failure)) {
                    return false;
                }

                break;
            }
            case 399: {
                if (!data(c, v, 8, 0x1f081d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 40, 8, 0x1ddf480, operation_failure) ||
                    !c.asset_pointer(v, 48, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }
                if (extended_wearable) {
                    // 当前 MP400 的 256B 根使用本地 24B 行；元素 +8/+16 各保留 type 6 槽。
                    if (!counted(c,
                            v,
                            64,
                            56,
                            24,
                            false,
                            0x1f081d0,
                            operation_failure,
                            [](Context &row_source, View row, diagnostics::Failure &issue) {
                        return row_source.asset_pointer(row, 8, 6, 0x1df0a90, issue) &&
                            row_source.asset_pointer(row, 16, 6, 0x1df0a90, issue);
                    })) {
                        return false;
                    }
                    c.describe_field(v, 64, {}, "u32(+0x38)", "256-byte root");
                } else if (!c.asset_pointer(v, 56, 6, 0x1df0a90, operation_failure) ||
                    !c.asset_pointer(v, 64, 6, 0x1df0a90, operation_failure)) {
                    return false;
                }
                const std::size_t shift = extended_wearable ? 16 : 0;
                if (!c.asset_pointer(v, 216 + shift, 192, 0x1f0e2d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 224 + shift, 192, 0x1f0e2d0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 232 + shift, 6, 0x1e5a030, operation_failure)) {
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
