#include <qcodex/localization/message.hpp>
// Physical XModel/XAnim bodies from the frozen vm.rs serialization loaders.
#include "zone.hpp"
#include "../../model_record.hpp"
#include "auxiliary.hpp"
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool model_name_text(ByteSpan bytes, std::optional<std::string> &output, diagnostics::Failure &failure) {
        if (bytes.empty() || bytes.back() != 0 || bytes.size() > 1024) {
            failure = {"invalid_content",
                localization::message("message.source.model_name_has_an_invalid_termination_or_length")};
            return false;
        }
        const auto body = bytes.first(bytes.size() - 1);
        if (std::ranges::find(body, 0) != body.end()) {
            failure = {
                "invalid_content", localization::message("message.source.model_name_has_an_interior_terminator")};
            return false;
        }
        if (body.empty()) {
            output.reset();
            return true;
        }
        std::string name(body.begin(), body.end());
        std::wstring validated;
        if (!io::decode_utf8(name, validated, failure)) {
            failure = {"invalid_content", localization::message("message.source.model_name_is_not_utf_8")};
            return false;
        }
        output = std::move(name);
        return true;
    }
    namespace {
        template<class T>
        bool model_scalar(Context &context,
            View parent,
            std::size_t offset,
            T &value,
            diagnostics::Failure &failure,
            std::uint32_t rva) {
            if (!context.field<T>(parent, offset, value, failure, rva)) {
                return false;
            }
            context.observe_model_field(
                parent, offset, {iw_fastfile::ModelFieldRead::Kind::scalar, sizeof(T), 0, 0, 0, std::is_signed_v<T>});
            return true;
        }

        bool remap(Context &c, View, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.physical<std::uint32_t>(read_1, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_1);
            return true;
        }
        /** @brief 保留 XAnim 事件名称槽的完整原生身份。高字来自独立的物理读取。 */
        bool animation_identifier(Context &c, View row, diagnostics::Failure &failure) {
            constexpr auto reader = 0x24da830;
            std::uint32_t low, high;
            if (!c.field<std::uint32_t>(row, 0, low, failure, reader) ||
                !c.physical<std::uint32_t>(high, failure, reader, 0)) {
                return false;
            }
            c.edit(c.data.script_string_sources, {row.allocation, row.offset}) = (std::uint64_t(high) << 32) | low;
            return true;
        }
        bool events(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!remap(c, v, operation_failure)) {
                return false;
            }

            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 4, read_1, operation_failure, 0x1f1bac0)) {
                return false;
            }
            std::optional<View> operation_checked;
            return array(c, v, 8, read_1, 8, true, 0x1f1bac0, operation_checked, operation_failure, remap);
        }
        bool animation_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t a;
            if (!c.field<std::uint16_t>(v, 8, a, operation_failure, 0x1f1b770)) {
                return false;
            }
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 20, read_1, operation_failure, 0x1f1b770)) {
                return false;
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 10, read_2, operation_failure, 0x1f1b770)) {
                return false;
            }
            const auto b = read_1, count = read_2;
            if (std::optional<View> validated_view;
                !array(c, v, 0, a, 4, true, 0x1f1b770, validated_view, operation_failure, animation_identifier)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 24, b, 16, true, 0x1f1b770, validated_view, operation_failure, events)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 32, count, 24, false, 0x1f1b770, validated_view, operation_failure, read_buffer)) {
                return false;
            }

            return true;
        }
        bool vectors(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto [slot, stride] :
                {std::pair{16, 4}, std::pair{24, 8}, std::pair{32, 12}, std::pair{40, 12}}) {
                std::uint32_t read_1;
                if (!model_scalar(c, v, 8, read_1, operation_failure, 0x1e1b770)) {
                    return false;
                }
                std::optional<View> operation_checked;
                if (!array(c, v, slot, read_1, stride, true, 0x1e1b770, operation_checked, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool channels(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1e732b0)) {
                return false;
            }
            std::uint16_t read_2;
            if (!model_scalar(c, v, 2, read_2, operation_failure, 0x1e732b0)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            const auto padded = (std::uint32_t(b) + 3u) & 0xfffcu;
            if (std::optional<View> validated_view;
                !array(c, v, 8, b, 2, true, 0x1e732b0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 16, b, 4, true, 0x1e732b0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 24, padded, 4, true, 0x1e732b0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 32, padded, 4, true, 0x1e732b0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    40,
                    b,
                    (std::uint32_t(a) + 3u) & 0xfffffffcu,
                    true,
                    0x1e732b0,
                    validated_view,
                    operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    48,
                    (std::uint32_t(a) * 4u + 16u) & 0xfffffff0u,
                    1,
                    true,
                    0x1e732b0,
                    validated_view,
                    operation_failure)) {
                return false;
            }

            return true;
        }
        bool channel_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t combined;
            if (!model_scalar(c, v, 0, combined, operation_failure, 0x1e73a10)) {
                return false;
            }
            std::uint16_t b;
            if (!model_scalar(c, v, 2, b, operation_failure, 0x1e73a10)) {
                return false;
            }
            const auto padded = (combined + 3u) & 0xfffcu;
            if (std::optional<View> validated_view; !array(c,
                    v,
                    8,
                    static_cast<std::size_t>(b) * padded,
                    2,
                    true,
                    0x1e73a10,
                    validated_view,
                    operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 16, padded, 4, true, 0x1e73a10, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool component(Context &c, View v, View parent, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1e73ba0)) {
                return false;
            }
            std::uint16_t read_2;
            if (!model_scalar(c, v, 2, read_2, operation_failure, 0x1e73ba0)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            std::uint8_t flag;
            if (!model_scalar(c, parent, 0, flag, operation_failure, 0x1e73ba0)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 8, a, 4, true, 0x1e73ba0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(
                    c, v, 16, static_cast<std::size_t>(a) * b, 1, true, 0x1e73ba0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 24, a / (flag ? 3 : 1), 2, true, 0x1e73ba0, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool group(Context &c, View v, View parent, diagnostics::Failure &operation_failure) {
            if (std::optional<View> validated_view;
                !array(c, v, 0, 1, 56, false, 0x1e73840, validated_view, operation_failure, channels)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 8, 1, 24, false, 0x1e73840, validated_view, operation_failure, channel_rows)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    16,
                    1,
                    32,
                    false,
                    0x1e73840,
                    validated_view,
                    operation_failure,
                    [parent](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return component(c, row, parent, operation_failure);
            })) {
                return false;
            }

            return true;
        }
        bool groups(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!model_scalar(c, v, 2, read_1, operation_failure, 0x1e74410)) {
                return false;
            }
            std::optional<View> operation_checked;
            return array(c,
                v,
                8,
                read_1,
                24,
                false,
                0x1e74410,
                operation_checked,
                operation_failure,
                [v](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return group(c, row, v, operation_failure);
            });
        }
        bool components(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1e74050)) {
                return false;
            }
            std::uint16_t read_2;
            if (!model_scalar(c, v, 2, read_2, operation_failure, 0x1e74050)) {
                return false;
            }
            std::uint16_t read_3;
            if (!model_scalar(c, v, 40, read_3, operation_failure, 0x1e74050)) {
                return false;
            }
            const auto a = read_1, b = read_2, count = read_3;
            if (std::optional<View> validated_view;
                !array(c, v, 8, a, 16, false, 0x1e74050, validated_view, operation_failure, groups)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 16, b, 4, false, 0x1e74050, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 24, b, 4, false, 0x1e74050, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 32, count, 2, false, 0x1e74050, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool skeleton(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1f289f0)) {
                return false;
            }
            std::uint8_t read_2;
            if (!model_scalar(c, v, 1, read_2, operation_failure, 0x1f289f0)) {
                return false;
            }
            std::uint8_t read_3;
            if (!model_scalar(c, v, 2, read_3, operation_failure, 0x1f289f0)) {
                return false;
            }
            std::uint8_t read_4;
            if (!model_scalar(c, v, 3, read_4, operation_failure, 0x1f289f0)) {
                return false;
            }
            const auto a = read_1, b = read_2, count = read_3, d = read_4;
            std::uint16_t read_5;
            if (!model_scalar(c, v, 4, read_5, operation_failure, 0x1f289f0)) {
                return false;
            }
            std::uint16_t read_6;
            if (!model_scalar(c, v, 6, read_6, operation_failure, 0x1f289f0)) {
                return false;
            }
            const auto n = read_5, m = read_6;
            const std::size_t total = static_cast<std::size_t>(m) + a;
            if (total < b) {
                operation_failure = c.failure(0x1f289f0,
                    6,
                    "invalid_input",
                    qcodex::localization::message("message.models.component_count_expression_underflows"));
                return false;
            }
            const auto tail = total - b;
            for (const auto [slot, stride] :
                {std::pair{16, 2}, std::pair{24, 12}, std::pair{32, 16}, std::pair{40, 8}}) {
                std::optional<View> operation_checked;
                if (!array(c, v, slot, n, stride, true, 0x1f289f0, operation_checked, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 48, 96, 0x1f1c990, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 56, 97, 0x1f124d0, operation_failure)) {
                return false;
            }

            if (std::optional<View> validated_view;
                !array(c, v, 64, count, 8, true, 0x1f289f0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 72, d, 8, true, 0x1f289f0, validated_view, operation_failure)) {
                return false;
            }
            for (const auto [slot, stride] : {std::pair{model_record::parents, std::size_t{2}},
                     std::pair<std::size_t, std::size_t>{88, 8},
                     std::pair<std::size_t, std::size_t>{96, 12}}) {
                std::optional<View> operation_checked;
                if (!array(c, v, slot, tail, stride, true, 0x1f289f0, operation_checked, operation_failure)) {
                    return false;
                }
            }
            if (std::optional<View> validated_view;
                !array(c, v, 104, a, 1, true, 0x1f289f0, validated_view, operation_failure)) {
                return false;
            }
            for (const auto [slot, stride] : {std::pair<std::size_t, std::size_t>{112, 32},
                     std::pair{model_record::identifiers, model_record::identifier_width},
                     std::pair<std::size_t, std::size_t>{128, 28}}) {
                std::optional<View> operation_checked;
                if (!array(c, v, slot, total, stride, true, 0x1f289f0, operation_checked, operation_failure)) {
                    return false;
                }
            }
            if (std::optional<View> validated_view;
                !array(c, v, 136, 1, 48, true, 0x1f289f0, validated_view, operation_failure, components)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 144, 1, 72, true, 0x1f289f0, validated_view, operation_failure, vectors)) {
                return false;
            }

            return true;
        }
        bool physics(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1f26f60)) {
                return false;
            }
            std::uint8_t read_2;
            if (!model_scalar(c, v, 1, read_2, operation_failure, 0x1f26f60)) {
                return false;
            }
            const auto n = read_1, kind = read_2;
            if (!c.asset_pointer(v, 8, kind == 4 ? 134 : 2, kind == 4 ? 0x1e99610 : 0x1e214d0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 16, 4, 0x1e8b170, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 24, 115, 0x1ed74c0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 32, 135, 0x1e8fa70, operation_failure)) {
                return false;
            }

            if (std::optional<View> validated_view; !array(c,
                    v,
                    40,
                    n,
                    8,
                    true,
                    0x1f26f60,
                    validated_view,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 105, 0x1e03b30, operation_failure);
            })) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 48, 1, 168, true, 0x1f26f60, validated_view, operation_failure)) {
                return false;
            }

            return true;
        }
        bool packed(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool compact = v.size == 48;
            const std::uint32_t reader = compact ? 0x1d4e7e0 : 0x1e9b5e0;
            std::uint8_t count;
            if (!model_scalar(c, v, compact ? 0x28 : 0x30, count, operation_failure, reader)) {
                return false;
            }
            std::uint8_t width = 0;
            if (!compact && !model_scalar(c, v, 0x31, width, operation_failure, reader)) {
                return false;
            }

            const std::size_t table_count = compact ? 2 : 3;
            for (std::size_t i = 0; i < table_count; ++i) {
                if (!c.with_stream(13, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    const auto size = i == 0 ? static_cast<std::size_t>(count) * 32
                        : i == 1             ? static_cast<std::size_t>(count) * 8
                                             : (static_cast<std::size_t>(width) + 1) * count + 12;
                    std::optional<View> operation_checked;
                    return array(ctx, v, i * 8, size, 1, true, reader, operation_checked, operation_failure);
                }, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!model_scalar(c, v, 32, read_1, operation_failure, 0x1e2d0c0)) {
                return false;
            }
            std::uint32_t read_2;
            if (!model_scalar(c, v, 0, read_2, operation_failure, 0x1ed8900)) {
                return false;
            }
            const auto mode = read_1, n = read_2;
            std::int32_t flags;
            if (!model_scalar(c, v, 4, flags, operation_failure, 0x1ed8900)) {
                return false;
            }
            if ((mode & 0xc0) == 0 || (mode & 0xc0) == 0x80) {
                std::optional<View> operation_checked;
                if (!array(c,
                        v,
                        8,
                        (mode >> 5) & 0xfffffff0u,
                        1,
                        false,
                        0x1e2d0c0,
                        operation_checked,
                        operation_failure)) {
                    return false;
                }
            }
            if (flags < 0 && (mode & 1)) {
                if (!c.with_stream(1, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    std::optional<View> operation_checked;
                    return array(ctx, v, 16, n, 1, false, 0x1ed8900, operation_checked, operation_failure);
                }, operation_failure)) {
                    return false;
                }

            } else {
                std::optional<View> operation_checked;
                if (!array(c, v, 16, flags < 0 ? n : 0, 1, false, 0x1ed8900, operation_checked, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool material_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!model_scalar(c, v, 8, read_1, operation_failure, 0x1f266b0)) {
                return false;
            }
            std::optional<View> operation_checked;
            return array(c,
                v,
                0,
                read_1,
                104,
                false,
                0x1f266b0,
                operation_checked,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!c.asset_pointer(row, 64, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(row, 72, 126, 0x1e14d40, operation_failure);
            });
        }
        bool bounds(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t n;
            if (!model_scalar(c, v, 0, n, operation_failure, 0x1f26310)) {
                return false;
            }
            std::uint16_t width;
            if (!model_scalar(c, v, 2, width, operation_failure, 0x1f26310)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 8, n, 4, true, 0x1f26310, validated_view, operation_failure)) {
                return false;
            }
            if (!c.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                std::optional<View> operation_checked;
                return array(ctx, v, 16, n, 4, true, 0x1f26310, operation_checked, operation_failure);
            }, operation_failure)) {
                return false;
            }

            return c.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                std::optional<View> operation_checked;
                return array(ctx,
                    v,
                    24,
                    static_cast<std::size_t>(width) * n,
                    4,
                    false,
                    0x1f26310,
                    operation_checked,
                    operation_failure);
            }, operation_failure);
        }
        bool bounds_channel_buffers(Context &c, View v, View owner, diagnostics::Failure &operation_failure) {
            std::uint32_t count;
            if (!model_scalar(c, owner, 0, count, operation_failure, 0x1fa3430)) {
                return false;
            }
            std::uint16_t read_1;
            if (!model_scalar(c, owner, 4, read_1, operation_failure, 0x1fa3430)) {
                return false;
            }
            std::uint16_t read_2;
            if (!model_scalar(c, owner, 6, read_2, operation_failure, 0x1fa3430)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            // The native sample product is unsigned 32-bit before widening to bytes.
            const std::uint32_t words = count * a * b;
            if (std::optional<View> validated_view;
                !array(c, v, 16, words, 4, true, 0x1fa3430, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    24,
                    static_cast<std::size_t>(a) * (static_cast<std::size_t>(b) + 1),
                    8,
                    true,
                    0x1fa3430,
                    validated_view,
                    operation_failure)) {
                return false;
            }

            return true;
        }
        bool bounds_channels(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!model_scalar(c, v, 0, read_1, operation_failure, 0x1fa2820)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 8, read_1, 4, true, 0x1fa2820, validated_view, operation_failure)) {
                return false;
            }
            for (const auto at : {16, 24}) {
                std::optional<View> operation_checked;
                if (!array(c,
                        v,
                        at,
                        1,
                        32,
                        true,
                        0x1fa2820,
                        operation_checked,
                        operation_failure,
                        [v](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return bounds_channel_buffers(c, row, v, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
        bool model_bounds(Context &c, View model, diagnostics::Failure &operation_failure) {
            return auxiliary::deferred_array(c,
                model,
                200,
                true,
                0x1fa3a80,
                [](Context &c,
                    auxiliary::ExtentValue &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                operation_output =
                    auxiliary::ExtentValue{1, c.alternative(WireLayout::model_bounds_descriptor) ? 16 : 40};
                return true;
            },
                [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                if (v.size == 40) {
                    return bounds(c, v, operation_failure);
                }
                if (std::optional<View> validated_view;
                    !array(c, v, 0, 1, 40, true, 0x1fa26a0, validated_view, operation_failure, bounds)) {
                    return false;
                }
                if (std::optional<View> validated_view;
                    !array(c, v, 8, 1, 32, true, 0x1fa26a0, validated_view, operation_failure, bounds_channels)) {
                    return false;
                }

                return true;
            },
                operation_failure);
        }
        bool model(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!model_scalar(c, v, 16, read_1, operation_failure, 0x1f27260)) {
                return false;
            }
            std::uint16_t read_2;
            if (!model_scalar(c, v, 22, read_2, operation_failure, 0x1f27260)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            std::uint8_t n;
            if (!model_scalar(c, v, 18, n, operation_failure, 0x1f27260)) {
                return false;
            }
            View read_3;
            if (!c.subview(v, 8, 8, read_3, operation_failure, 0x1f27260)) {
                return false;
            }
            if (!string_field(c, read_3, 0, 0x1e07a10, operation_failure)) {
                return false;
            }
            if (c.model_name_fields) {
                return true;
            }

            if (std::optional<View> validated_view;
                !array(c, v, 88, 1, 32, true, 0x1f27260, validated_view, operation_failure)) {
                return false;
            }
            if (!c.asset_pointer(v, 112, 73, 0x1de91d0, operation_failure)) {
                return false;
            }

            if (std::optional<View> validated_view; !array(c,
                    v,
                    model_record::skeletal_slot,
                    1,
                    model_record::skeletal_size,
                    true,
                    0x1f27260,
                    validated_view,
                    operation_failure,
                    skeleton)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 104, 1, 56, true, 0x1f27260, validated_view, operation_failure, physics)) {
                return false;
            }
            if (!c.asset_pointer(v, 120, 255, 0x1dfad20, operation_failure)) {
                return false;
            }

            if (!auxiliary::deferred_array(c,
                    v,
                    0x80,
                    true,
                    0x1f27260,
                    [](Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                // 0x1de7130 / 0x216fb76 引用 48 字节子体，只有两个流 13 载荷入口。
                const std::size_t size = source.alternative(WireLayout::model_packed48) ? 48 : 56;
                extent = {1, size};
                return true;
            },
                    packed,
                    operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    model_record::materials,
                    a,
                    8,
                    true,
                    0x1f27260,
                    validated_view,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 10, 0x1dc1420, operation_failure);
            })) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    model_record::lods,
                    n,
                    model_record::lod_size,
                    true,
                    0x1f27260,
                    validated_view,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 7, 0x1f22fd0, operation_failure);
            })) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 152, a, 4, true, 0x1f27260, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    168,
                    b,
                    72,
                    true,
                    0x1f27260,
                    validated_view,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                View read_1;
                if (!c.subview(row, 32, 40, read_1, operation_failure, 0x1e2d0c0)) {
                    return false;
                }
                return buffer(c, read_1, operation_failure);
            })) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 176, 1, 16, false, 0x1f27260, validated_view, operation_failure, material_rows)) {
                return false;
            }
            if (!c.asset_pointer(v, 184, 221, 0x1dfa380, operation_failure)) {
                return false;
            }

            if (std::optional<View> validated_view;
                !array(c, v, 192, 1, 176, false, 0x1f27260, validated_view, operation_failure)) {
                return false;
            }
            if (!model_bounds(c, v, operation_failure)) {
                return false;
            }

            std::optional<View> operation_checked;
            return array(c,
                v,
                208,
                1,
                16,
                false,
                0x1f27260,
                operation_checked,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!model_scalar(c, row, 12, read_1, operation_failure, 0x1e73070)) {
                    return false;
                }
                if (std::optional<View> validated_view; !array(c,
                        row,
                        0,
                        read_1,
                        8,
                        false,
                        0x1e73070,
                        validated_view,
                        operation_failure,
                        [](Context &c, View slot, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(slot, 0, 241, 0x1e72010, operation_failure);
                })) {
                    return false;
                }
                return true;
            });
        }
        bool transition_bytes(Context &c, View v, View owner, diagnostics::Failure &operation_failure) {
            std::uint64_t read_2;
            if (!c.field<std::uint64_t>(v, 0, read_2, operation_failure, 0x1e958c0)) {
                return false;
            }
            if (read_2) {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(owner, 40, read_1, operation_failure, 0x1e958c0)) {
                    return false;
                }
                std::optional<View> validation;
                if (!array(c, v, 0, read_1, 4, false, 0x1e958c0, validation, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(v, 16, read_4, operation_failure, 0x1e958c0)) {
                return false;
            }
            if (read_4) {
                std::uint64_t read_3;
                if (!c.field<std::uint64_t>(v, 8, read_3, operation_failure, 0x1e958c0)) {
                    return false;
                }
                std::optional<View> validation;
                if (!array(c, v, 16, read_3, 1, false, 0x1e958c0, validation, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool transition_set(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint64_t v_field_8_value;
            if (!c.field<std::uint64_t>(v, 8, v_field_8_value, operation_failure, 0x1e95fe0)) {
                return false;
            }
            if (v_field_8_value) {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 40, read_1, operation_failure, 0x1e95fe0)) {
                    return false;
                }
                std::optional<View> operation_checked;
                if (!array(c, v, 8, read_1, 8, false, 0x1e95fe0, operation_checked, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_4;
            if (!c.field<std::uint64_t>(v, 16, read_4, operation_failure, 0x1e95fe0)) {
                return false;
            }
            if (read_4) {
                std::uint16_t read_3;
                if (!c.field<std::uint16_t>(v, 40, read_3, operation_failure, 0x1e95fe0)) {
                    return false;
                }
                std::optional<View> operation_checked;
                if (!array(c, v, 16, read_3, 2, false, 0x1e95fe0, operation_checked, operation_failure)) {
                    return false;
                }
            }

            std::uint64_t read_6;
            if (!c.field<std::uint64_t>(v, 24, read_6, operation_failure, 0x1e95fe0)) {
                return false;
            }
            if (read_6) {
                std::uint16_t read_5;
                if (!c.field<std::uint16_t>(v, 42, read_5, operation_failure, 0x1e95fe0)) {
                    return false;
                }
                std::optional<View> operation_checked;
                if (!array(c,
                        v,
                        24,
                        read_5,
                        48,
                        false,
                        0x1e95fe0,
                        operation_checked,
                        operation_failure,
                        [v](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(row, 8, read_2, operation_failure, 0x1e95ab0)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint16_t read_1;
                        if (!c.field<std::uint16_t>(row, 40, read_1, operation_failure, 0x1e95ab0)) {
                            return false;
                        }
                        std::optional<View> operation_checked;
                        if (!array(c, row, 8, read_1, 8, false, 0x1e95ab0, operation_checked, operation_failure)) {
                            return false;
                        }
                    }

                    View read_3;
                    if (!c.subview(row, 16, 24, read_3, operation_failure, 0x1e95ab0)) {
                        return false;
                    }
                    return transition_bytes(c, read_3, v, operation_failure);
                })) {
                    return false;
                }
            }

            std::uint64_t read_8;
            if (!c.field<std::uint64_t>(v, 32, read_8, operation_failure, 0x1e95fe0)) {
                return false;
            }
            if (read_8) {
                std::uint16_t read_7;
                if (!c.field<std::uint16_t>(v, 44, read_7, operation_failure, 0x1e95fe0)) {
                    return false;
                }
                std::optional<View> operation_checked;
                if (!array(c,
                        v,
                        32,
                        read_7,
                        40,
                        false,
                        0x1e95fe0,
                        operation_checked,
                        operation_failure,
                        [v](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    View read_1;
                    if (!c.subview(row, 8, 24, read_1, operation_failure, 0x1e95fe0)) {
                        return false;
                    }
                    return transition_bytes(c, read_1, v, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool models_supports(std::uint32_t kind) {
        return kind == 6 || kind == 8 || kind == 286;
    }
    bool walk_model(Context &ctx, diagnostics::Failure &operation_failure) {
        const auto kind = ctx.kind;
        std::pair<View, bool> read_1;
        if (!ctx.read(kind == 6 ? 144 : kind == 8 ? model_record::root_size : 48, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (kind == 8) {
                if (!model(c, header, operation_failure)) {
                    return false;
                }

            } else if (kind == 286) {
                if (!transition_set(c, header, operation_failure)) {
                    return false;
                }

            } else {
                View read_1;
                if (!c.subview(header, 72, 40, read_1, operation_failure, 0x1f1b4d0)) {
                    return false;
                }
                if (!animation_descriptor(c, read_1, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(header, 112, 358, 0x1f1bd20, operation_failure)) {
                    return false;
                }

                if (std::optional<View> validated_view;
                    !array(c, header, 120, 1, 72, true, 0x1f1b4d0, validated_view, operation_failure, vectors)) {
                    return false;
                }
                std::uint8_t read_2;
                if (!c.field<std::uint8_t>(header, 136, read_2, operation_failure, 0x1f1b4d0)) {
                    return false;
                }
                if (std::optional<View> validated_view; !array(c,
                        header,
                        128,
                        read_2,
                        8,
                        false,
                        0x1f1b4d0,
                        validated_view,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 10, 0x1dc1420, operation_failure);
                })) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
