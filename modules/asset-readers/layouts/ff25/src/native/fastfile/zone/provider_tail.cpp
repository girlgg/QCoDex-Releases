#include <qcodex/localization/message.hpp>
// Remaining provider-tail records and their source animation-table child.
#include "zone.hpp"
#include "variant_buffers.hpp"
#include "weapons.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool script(Context &c,
            View v,
            std::size_t at,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva = 0x24da830) {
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
            return script(c, v, 0, operation_failure);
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

            Count read_2;
            if (!c.field<Count>(v, at, read_2, operation_failure, rva)) {
                return false;
            }
            const auto n = static_cast<std::size_t>(read_2);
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
        bool box203(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !reference_array(c,
                    v,
                    0,
                    1,
                    24,
                    true,
                    rva,
                    [&](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, at, 203, 0x1dd8660, operation_failure);
            },
                    false,
                    validated_view,
                    operation_failure)) {
                return false;
            }

            return true;
        }
        bool ai_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 95, 0x1dcaba0, operation_failure)) {
                return false;
            }

            if (!counted<std::int32_t>(c,
                    v,
                    8,
                    16,
                    8,
                    false,
                    0x1dd0c10,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 266, 0x1dcf8c0, operation_failure);
            })) {
                return false;
            }

            for (const auto at : {20, 24, 28, 32, 36, 40, 44, 48, 52}) {
                if (!script(c, v, at, operation_failure, 0x1dd0c10)) {
                    return false;
                }
            }

            return true;
        }
        bool ai_row72(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 4, 8}) {
                if (!script(c, v, at, operation_failure, 0x1dd11c0)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 16, 56, read_1, operation_failure, 0x1dd11c0)) {
                return false;
            }
            return ai_descriptor(c, read_1, operation_failure);
        }
        bool ai_row32(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 4, 8, 12}) {
                if (!script(c, v, at, operation_failure, 0x1dd1de0)) {
                    return false;
                }
            }
            return counted<std::int32_t>(c,
                v,
                24,
                16,
                8,
                false,
                0x1dd1de0,
                operation_failure,
                [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                if (!script(c, v, 0, operation_failure, 0x1dd1de0)) {
                    return false;
                }

                return script(c, v, 4, operation_failure, 0x1dd1de0);
            });
        }
        // Type92 has a different ABI: begin_reference precedes its strict signed
        // count check, and checked_size reports the count field, not the pointer.
        bool animation_rows(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                return false;
            }
            std::int32_t n;
            if (!c.field<std::int32_t>(v, at, n, operation_failure, rva)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(rva,
                    at,
                    "invalid_input",
                    qcodex::localization::message("message.provider-tail.negative_signed_animation_table_count"));
                return false;
            }
            const auto count = static_cast<std::size_t>(n);
            std::size_t read_1;
            if (!c.checked_size(count, stride, read_1, operation_failure, rva, at)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
            if (!c.read(read_1, read_2, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_2;
            qcodex::asset_readers::ff25::native::fastfile::zone::View rows;
            if (!c.bind_reference(ref, data, rows, operation_failure)) {
                return false;
            }
            if (recurse && child) {
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                    if (!c.subview(rows, i * stride, stride, read_3, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(c, read_3, operation_failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool conditional24(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 0, read_1, operation_failure, 0x1deab30)) {
                return false;
            }
            if (read_1 == 1) {
                if (!script(c, v, 8, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool descriptor24(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script(c, v, 8, operation_failure)) {
                return false;
            }

            return animation_rows(c, v, 16, 4, 24, 0x1deab30, operation_failure, conditional24);
        }
        bool descriptor16(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script(c, v, 0, operation_failure)) {
                return false;
            }

            return animation_rows(c, v, 8, 4, 24, 0x1deadd0, operation_failure, conditional24);
        }
        bool array16(Context &c, View v, diagnostics::Failure &operation_failure) {
            return animation_rows(c, v, 8, 4, 24, 0x1de9790, operation_failure, conditional24);
        }
        bool array32(Context &c, View v, diagnostics::Failure &operation_failure) {
            return animation_rows(c, v, 0, 12, 24, 0x1deaff0, operation_failure, conditional24);
        }
        bool descriptors392(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (std::size_t at = 0; at < 384; at += 24) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, at, 24, read_1, operation_failure, 0x1deb3e0)) {
                    return false;
                }
                if (!descriptor24(c, read_1, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool union400(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t v_field_392_value;
            if (!c.field<std::uint8_t>(v, 392, v_field_392_value, operation_failure, 0x1debc10)) {
                return false;
            }
            switch (v_field_392_value) {
            case 3: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 0, 392, read_2, operation_failure, 0x1debc10)) {
                    return false;
                }
                if (!descriptors392(c, read_2, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
                if (!c.subview(v, 0, 32, read_5, operation_failure, 0x1debc10)) {
                    return false;
                }
                if (!array32(c, read_5, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!c.subview(v, 32, 32, read_6, operation_failure, 0x1debc10)) {
                    return false;
                }
                if (!array32(c, read_6, operation_failure)) {
                    return false;
                }

                break;
            }
            case 1: {
                for (std::size_t at = 0; at < 128; at += 16) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
                    if (!c.subview(v, at, 16, read_8, operation_failure, 0x1debc10)) {
                        return false;
                    }
                    if (!descriptor16(c, read_8, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            default: {
                break;
            }
            }

            return true;
        }
        bool animation1336(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!animation_rows(c, v, 0, 1200, 4, 0x1dec0a0, operation_failure)) {
                return false;
            }

            if (!animation_rows(c, v, 8, 1204, 4, 0x1dec0a0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 16, 400, read_1, operation_failure, 0x1dec0a0)) {
                return false;
            }
            if (!union400(c, read_1, operation_failure)) {
                return false;
            }

            for (const auto at : {1216, 1220, 1320, 1324}) {
                if (!script(c, v, at, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 416, 392, read_2, operation_failure, 0x1dec0a0)) {
                return false;
            }
            if (!descriptors392(c, read_2, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!c.subview(v, 808, 392, read_3, operation_failure, 0x1dec0a0)) {
                return false;
            }
            return descriptors392(c, read_3, operation_failure);
        }
        bool conditional40(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 8, read_1, operation_failure, 0x1ded1e0)) {
                return false;
            }
            if (read_1 == 1) {
                if (!script(c, v, 16, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool pair40(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 32, read_1, operation_failure, 0x1ded1e0)) {
                return false;
            }
            if (read_1 == 2) {
                if (!conditional40(c, v, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool union32(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t v_field_24_value;
            if (!c.field<std::uint8_t>(v, 24, v_field_24_value, operation_failure, 0x1dea030)) {
                return false;
            }
            switch (v_field_24_value) {
            case 0: {
            }
            case 1: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 0, 24, read_2, operation_failure, 0x1dea030)) {
                    return false;
                }
                if (!descriptor24(c, read_2, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
            }
            case 4: {
                if (!script(c, v, 0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 9: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!c.subview(v, 0, 16, read_4, operation_failure, 0x1dea030)) {
                    return false;
                }
                if (!descriptor16(c, read_4, operation_failure)) {
                    return false;
                }

                break;
            }
            case 10: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!c.subview(v, 0, 16, read_6, operation_failure, 0x1dea030)) {
                    return false;
                }
                if (!array16(c, read_6, operation_failure)) {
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
        bool animation92(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script(c, v, 8, operation_failure)) {
                return false;
            }

            if (!animation_rows(c, v, 16, 72, 40, 0x1ded1e0, operation_failure, conditional40)) {
                return false;
            }

            if (!animation_rows(c, v, 24, 76, 16, 0x1ded1e0, operation_failure)) {
                return false;
            }

            if (!animation_rows(c, v, 32, 80, 1336, 0x1ded1e0, operation_failure, animation1336)) {
                return false;
            }

            if (!animation_rows(c, v, 40, 84, 96, 0x1ded1e0, operation_failure)) {
                return false;
            }

            if (!animation_rows(c, v, 48, 88, 40, 0x1ded1e0, operation_failure, pair40)) {
                return false;
            }

            if (!animation_rows(c, v, 56, 92, 32, 0x1ded1e0, operation_failure, union32)) {
                return false;
            }

            if (!animation_rows(c, v, 64, 96, 8, 0x1ded1e0, operation_failure, script_row)) {
                return false;
            }

            for (const auto at : {104, 108, 112}) {
                if (!script(c, v, at, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{281, 104},
            {155, 32},
            {376, 192},
            {151, 184},
            {322, 24},
            {386, 40},
            {184, 24},
            {229, 32},
            {228, 24},
            {309, 16},
            {159, 248},
            {336, 24},
            {92, 128},
            {405, 144}};
    } // namespace
    bool provider_tail_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_provider_tail(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.provider-tail.provider_tail_reader_has_not_been_migrated"));
            return false;
        }
        const auto size = kind == 309 && c.alternative(WireLayout::gobo_root48) ? 48
            : kind == 159 && c.alternative(WireLayout::moving_platform_root296) ? 296
            : kind == 159 && c.alternative(WireLayout::moving_platform)         ? 272
            : kind == 151 && c.alternative(WireLayout::ai_interaction_root176)  ? 176
            : kind == 405 && c.alternative(WireLayout::sound_project_settings)
            ? (c.alternative(WireLayout::sound_project_compact) ? 280 : 288)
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
            case 281: {
                if (!c.asset_pointer(v, 8, 327, 0x1f08a60, operation_failure)) {
                    return false;
                }

                break;
            }
            case 155: {
                if (!counted(c,
                        v,
                        16,
                        8,
                        8,
                        false,
                        0x1e28270,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 154, 0x1e27160, operation_failure);
                })) {
                    return false;
                }

                if (!counted(c, v, 24, 8, 4, false, 0x1e28270, operation_failure)) {
                    return false;
                }

                break;
            }
            case 376: {
                if (!counted<std::uint64_t>(c,
                        v,
                        16,
                        8,
                        8,
                        false,
                        0x1e26030,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 378, 0x1e1ba40, operation_failure);
                })) {
                    return false;
                }

                if (c.source_request_fields) {
                    std::uint64_t frontend;
                    if (!c.field(v, 32, frontend, operation_failure, 0x1e26030)) {
                        return false;
                    }
                    if (!frontend) {
                        return true;
                    }
                    // +18 的384是原生40B纯标量根。仍执行真实 pointer loader：普通命名键
                    // 不消费输入，匿名内联/名称字符串则按原分支消费，不能裸跳 frontend 的前序。
                    if (!c.asset_pointer(v, 24, 384, 0x1e25950, operation_failure)) {
                        return false;
                    }
                    return c.asset_pointer(v, 32, 378, 0x1e1ba40, operation_failure);
                }
                if (!c.asset_pointer(v, 24, 384, 0x1e25950, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 378, 0x1e1ba40, operation_failure)) {
                    return false;
                }

                for (const auto at : {40, 48, 56, 64, 72, 80, 88, 96, 104, 112}) {
                    if (!string_field(c, v, at, 0x1e26030, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 151: {
                if (!script(c, v, 16, operation_failure, 0x1dd11c0)) {
                    return false;
                }

                for (const auto [slot, at] :
                    {std::pair{48, 40}, std::pair{64, 56}, std::pair{80, 72}, std::pair{96, 88}, std::pair{112, 104}}) {
                    if (!counted<std::int32_t>(c, v, slot, at, 4, false, 0x1dd11c0, operation_failure, script_row)) {
                        return false;
                    }
                }
                if (!counted<std::int32_t>(c, v, 24, 136, 72, false, 0x1dd11c0, operation_failure, ai_row72)) {
                    return false;
                }

                if (!counted<std::int32_t>(c, v, 128, 120, 32, false, 0x1dd11c0, operation_failure, ai_row32)) {
                    return false;
                }

                if (!c.asset_pointer(v, 32, 92, 0x1dd18a0, operation_failure)) {
                    return false;
                }

                // MP 01C76CA1 将同一 32 字节表内嵌在 176 字节根的 +0x90。
                const bool current_mp = v.size == 176;
                if (!data(c, v, current_mp ? 144 : 152, current_mp ? 0x1c76760 : 0x1dd11c0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 322: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 8, 16, read_2, operation_failure, 0x1df2170)) {
                    return false;
                }
                if (!weapon::body_1df25e0(c, read_2, operation_failure)) {
                    return false;
                }

                break;
            }
            case 386: {
                if (!data(c, v, 8, 0x1ef9ef0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 184: {
                if (!counted(c,
                        v,
                        16,
                        8,
                        8,
                        false,
                        0x1e97b00,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 183, 0x1e96d20, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 229: {
                if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                    !reference_array(c,
                        v,
                        8,
                        10,
                        8,
                        true,
                        0x1e79940,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return box203(c, v, 0, 0x1ed6e90, operation_failure);
                },
                        false,
                        validated_view,
                        operation_failure)) {
                    return false;
                }
                if (!counted(c,
                        v,
                        24,
                        16,
                        8,
                        true,
                        0x1e79940,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return box203(c, v, 16, 0x1dd8410, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 228: {
                if (!counted(c,
                        v,
                        16,
                        8,
                        8,
                        true,
                        0x1e79f30,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(v, 0, 203, 0x1dd8660, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 309: {
                if (v.size == 48) {
                    // MP455 1CABD40：内嵌 Header40，mode 控制两段来源的真实消费。
                    View buffer;
                    if (!c.subview(v, 8, 40, buffer, operation_failure, 0x1cabd40) ||
                        !read_variant_buffer(c, buffer, operation_failure)) {
                        return false;
                    }
                } else if (!c.asset_pointer(v, 8, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                break;
            }
            case 159: {
                if (!c.asset_pointer(v, 32, 106, 0x1dfd4b0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 336: {
                if (!counted(c, v, 16, 8, 20, true, 0x1e0c820, operation_failure)) {
                    return false;
                }

                break;
            }
            case 92: {
                if (!animation92(c, v, operation_failure)) {
                    return false;
                }

                break;
            }
            case 405: {
                if (v.size == 288 || v.size == 280) {
                    if (!c.asset_pointer(v, 32, 397, 0x1f38a10, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 40, 234, 0x1f39610, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 48, 234, 0x1f39610, operation_failure)) {
                        return false;
                    }

                    if (!counted(c,
                            v,
                            56,
                            v.size == 280 ? 244 : 248,
                            32,
                            false,
                            0x1f3d5d0,
                            operation_failure,
                            [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                        if (!c.asset_pointer(row, 0, 234, 0x1f39610, operation_failure)) {
                            return false;
                        }

                        return c.asset_pointer(row, 8, 14, 0x1e29540, operation_failure);
                    })) {
                        return false;
                    }

                    if (!c.asset_pointer(v, 64, 110, 0x1e2b270, operation_failure)) {
                        return false;
                    }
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
