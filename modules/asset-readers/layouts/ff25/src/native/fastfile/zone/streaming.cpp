#include <qcodex/localization/message.hpp>
// Type76 physical descriptors and pose metadata from variants.rs.
#include "auxiliary.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool streaming_directory_layout(
        std::size_t size, StreamingDirectoryLayout &operation_output, diagnostics::Failure &operation_failure) {
        if (size == 224) {
            operation_output = StreamingDirectoryLayout{0x88, 0xc0, 0x98, 0xc4, false};
            return true;
        }
        if (size == 200) {
            operation_output = StreamingDirectoryLayout{0x70, 0xa8, 0x80, 0xac, true};
            return true;
        }
        operation_failure = diagnostics::Failure{
            "unsupported_layout", localization::message("message.streaming.metadata_layout_is_not_supported")};
        return false;
    }
    namespace {
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &body = {}) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c, v, slot, read_1, stride, gate, rva, validation, operation_failure, body);
        }
        bool normalized_type(Context &c,
            View v,
            std::size_t at,
            std::uint32_t &operation_output,
            diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, 0x23181f0)) {
                return false;
            }
            const auto kind = type_kind(read_1);
            if (!kind) {
                operation_failure = c.failure(0x23181f0,
                    at,
                    "semantic_unknown",
                    qcodex::localization::message(
                        "message.streaming.dynamic_field_type_hash_is_absent_from_frozen_registry"));
                return false;
            }
            operation_output = *kind;
            return true;
        }
        bool string_kind(std::uint32_t kind) {
            return kind == 8 || kind == 56 || kind == 57 || kind == 114;
        }
        bool dynamic_string(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!normalized_type(c, v, 8, read_1, operation_failure)) {
                return false;
            }

            if (string_kind(read_1)) {
                if (!string_field(c, v, 0, 0x1e20fe0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool indexed_string(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 12, read_1, operation_failure, 0x1f5b330)) {
                return false;
            }
            if (string_kind(read_1)) {
                if (!string_field(c, v, 0, 0x1f5b330, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        /** @brief 无关资源行只消费其原物理布局；命名键不带正文，内联/字符串键仍须有序读取。 */
        bool descriptor_asset(
            Context &c, View row, std::uint32_t kind, std::uint32_t rva, diagnostics::Failure &failure) {
            if (!c.source_request_fields) {
                return c.asset_pointer(row, 0, kind, rva, failure);
            }
            std::uint64_t key;
            if (!c.field(row, 0, key, failure, rva)) {
                return false;
            }
            const auto masked = key & name_mask;
            if (masked == name_mask || masked == 0x3fffffffffffffff) {
                failure = c.failure(
                    rva, 0, "dependency_unresolved", "Source request metadata follows an inline streaming resource");
                return false;
            }
            // asset_pointer 的普通数值键只查登记/复制默认图像，不消费输入或写字符串/共享池。
            // 这些资源不属于文件名投影；不建立其 binding，也不授予任何图像或 canonical 资格。
            return true;
        }
        bool typed_assets(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t kind;
            if (!normalized_type(c, v, 12, kind, operation_failure)) {
                return false;
            }

            return counted(c,
                v,
                0,
                8,
                8,
                true,
                0x1f23900,
                operation_failure,
                [kind](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return descriptor_asset(c, row, kind, 0x1f23ad0, operation_failure);
            });
        }
        bool descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 24, read_1, operation_failure, 0x1dd5490)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 36, read_2, operation_failure, 0x1dd5490)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            // Native ECX/EAX operations wrap before counts widen to host size.
            const std::uint32_t total = a + b, words = ((a << 4) + 31u) >> 5;
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view; !array(c,
                    v,
                    0,
                    total,
                    8,
                    true,
                    0x1dd5490,
                    validated_view,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return descriptor_asset(c, row, 14, 0x1dd5490, operation_failure);
            })) {
                return false;
            }
            if (std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validated_view;
                !array(c, v, 8, words, 4, true, 0x1dd5490, validated_view, operation_failure)) {
                return false;
            }
            return counted(c, v, 16, 28, 16, true, 0x1dd5490, operation_failure, typed_assets);
        }
        bool frame(Context &c,
            View row,
            std::optional<View> lengths,
            std::size_t index,
            diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(row, 0, key, operation_failure, 0x1edacd0)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(row, 0, 0x1edacd0, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, true, ref, operation_failure)) {
                return false;
            }
            if (!ref.inline_data) {
                return true;
            }
            if (!lengths) {
                operation_failure = c.failure(0x24d7120,
                    index * 2,
                    "input_missing",
                    qcodex::localization::message(
                        "message.streaming.frame_length_is_absent_from_materialized_u16_array"));
                return false;
            }
            std::uint16_t count;
            if (!c.field<std::uint16_t>(*lengths, index * 2, count, operation_failure, 0x24d7120)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(static_cast<std::size_t>(count) * 2, read_1, operation_failure)) {
                return false;
            }
            const auto [data, _] = read_1;
            if (qcodex::asset_readers::ff25::native::fastfile::zone::View validated_view;
                !c.bind_reference(ref, data, validated_view, operation_failure)) {
                return false;
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool pose_pair(Context &c, View pair, View pose, diagnostics::Failure &operation_failure) {
            std::uint32_t n;
            if (!c.field<std::uint32_t>(pose, 0x4c, n, operation_failure, 0x1eda080)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> lengths;
            if (!array(c, pair, 0, n, 2, true, 0x1eda080, lengths, operation_failure)) {
                return false;
            }
            std::size_t index = 0;
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c,
                pair,
                8,
                n,
                8,
                true,
                0x1eda080,
                validation,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return frame(c, row, lengths, index++, operation_failure);
            });
        }
        bool pose(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0x30, 0x48, 4, false, 0x1ee3cf0, operation_failure)) {
                return false;
            }

            for (std::size_t n = 0; n < 3; ++n) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, n * 16, 16, read_1, operation_failure, 0x1ee3cf0)) {
                    return false;
                }
                if (!pose_pair(c, read_1, v, operation_failure)) {
                    return false;
                }
            }
            if (!counted(c, v, 0x38, 0x4c, 2, false, 0x1ee3cf0, operation_failure)) {
                return false;
            }

            return counted(c, v, 0x40, 0x4c, 2, false, 0x1ee3cf0, operation_failure);
        }
        bool string_table(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    8,
                    0,
                    8,
                    false,
                    0x1ee4200,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1e07a10, operation_failure);
            })) {
                return false;
            }

            return counted(c, v, 16, 0, 4, false, 0x1ee4200, operation_failure);
        }
        bool reference_row(Context &c, View row, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(row, 0x4d, read_1, operation_failure, 0x1ee4360)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(c, row, 0, read_1, 8, false, 0x1ee4360, operation_checked_value, operation_failure);
        }
        bool extra(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint16_t n;
            if (!c.field<std::uint16_t>(v, 20, n, operation_failure, 0x1e01ca0)) {
                return false;
            }
            if (!counted(c, v, 0, 16, 1, true, 0x1e01ca0, operation_failure)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(c, v, 8, n, 4, true, 0x1e01ca0, operation_checked_value, operation_failure);
        }
        bool metadata(Context &c, View v, diagnostics::Failure &operation_failure, bool remainder) {
            qcodex::asset_readers::ff25::native::fastfile::zone::StreamingDirectoryLayout directory;
            if (!streaming_directory_layout(v.size, directory, operation_failure)) {
                return false;
            }
            const std::size_t shift = v.size == 200 ? 24 : 0;
            if (!shift) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, 0, 24, read_1, operation_failure, 0x1eda840)) {
                    return false;
                }
                if (!string_table(c, read_1, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, shift ? 0 : 24, 80, read_2, operation_failure, 0x1eda840)) {
                return false;
            }
            if (!pose(c, read_2, operation_failure)) {
                return false;
            }

            if (!counted(c, v, 0x80 - shift, 0xbc - shift, 16, false, 0x1eda840, operation_failure, dynamic_string)) {
                return false;
            }

            if (!counted(c,
                    v,
                    directory.file_rows,
                    directory.file_count,
                    40,
                    false,
                    0x1eda840,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 0, 0x1ee4040, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    directory.asset_rows,
                    directory.asset_count,
                    16,
                    false,
                    0x1eda840,
                    operation_failure,
                    directory.indexed_types ? Child{indexed_string} : Child{dynamic_string})) {
                return false;
            }

            // 当前 SP 1E7DFA0 的 200B 目录在 +78/+BC 交 1DAB960：32B rows 的 +10 为字符串。
            // 22F5072 的登记消费者独立使用相同布局；224B 目录仍保留其原有 56B/+0 布局。
            const bool compact = v.size == 200;
            if (!counted(c,
                    v,
                    0x90 - shift,
                    0xd4 - shift,
                    compact ? 32 : 56,
                    false,
                    compact ? 0x1dab960 : 0x1eda840,
                    operation_failure,
                    [compact](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, compact ? 16 : 0, compact ? 0x1dab960 : 0x1e133b0, operation_failure);
            })) {
                return false;
            }

            if (!remainder) {
                return true;
            }
            if (!counted(c, v, 0xa0 - shift, 0xc8 - shift, 80, false, 0x1eda840, operation_failure, reference_row)) {
                return false;
            }

            if (!counted(c, v, 0xa8 - shift, 0xd8 - shift, 80, false, 0x1eda840, operation_failure, reference_row)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(
                c, v, 0xb0 - shift, 1, 24, false, 0x1eda840, operation_checked_value, operation_failure, extra);
        }
        bool string_entries(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c,
                v,
                8,
                4,
                16,
                false,
                0x1e67210,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return string_field(c, row, 8, 0x1e67110, operation_failure);
            });
        }
    } // namespace
    bool walk_streaming_info(Context &ctx, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(144, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::uint64_t directory, synthetic;
            if (!c.field(header, 128, directory, operation_failure, 0x1eda620) ||
                !c.field(header, 136, synthetic, operation_failure, 0x1eda620)) {
                return false;
            }
            if (c.source_request_fields && !directory && !synthetic) {
                return true;
            }
            for (const auto at : {8, 0x30, 0x58}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(header, at, 40, read_1, operation_failure, 0x1eda620)) {
                    return false;
                }
                if (!descriptor(c, read_1, operation_failure)) {
                    return false;
                }
            }
            if (!auxiliary::variant_body(c,
                    header,
                    0x80,
                    224,
                    200,
                    WireLayout::streaming_metadata,
                    0x1f51360,
                    [synthetic](Context &c, View v, diagnostics::Failure &failure) {
                return metadata(c, v, failure, !c.source_request_fields || synthetic != 0);
            },
                    operation_failure)) {
                return false;
            }

            if (c.source_request_fields && !synthetic) {
                return true;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(
                c, header, 0x88, 1, 16, false, 0x1eda620, operation_checked_value, operation_failure, string_entries);
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
