#pragma once
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include "../native/xanim.hpp"
#include <algorithm>

namespace qcodex::asset_readers::ff25::catalog_detail {
    /** @brief 投影 MP/SP 独立加载链均确认的 144 B XAnim 和本地子结构，不解压外部流。
     * @note 原标识重映射的额外 high32 不冒充运行时 ID；未定名字节保持 Bytes。
     */
    template<class Access, class Position>
    bool animation_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> raw,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        using asset::DataValue;
        std::size_t shift;
        if (!native::xanim::header_layout(raw, shift, failure)) {
            return false;
        }
        const SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
            {"slot_08", 8, 8, "serialized slot", true},
            {"framerate", 0x14 + shift, 4, "f32 LE"},
            {"seconds_reciprocal", 0x18 + shift, 4, "f32 LE"},
            {"narrow_frame_bytes", 0x1c + shift, 2, "u16 LE"},
            {"numframes", 0x26 + shift, 2, "u16 LE"},
            {"channel_count_class_0", 0x2c + shift, 2, "u16 LE"},
            {"channel_count_class_1", 0x2e + shift, 2, "u16 LE"},
            {"channel_count_class_2", 0x30 + shift, 2, "u16 LE"},
            {"channel_count_class_3", 0x32 + shift, 2, "u16 LE"},
            {"channel_count_class_4", 0x34 + shift, 2, "u16 LE"},
            {"channel_count_class_5", 0x36 + shift, 2, "u16 LE"},
            {"channel_count_class_6", 0x38 + shift, 2, "u16 LE"},
            {"channel_count_class_7", 0x3a + shift, 2, "u16 LE"},
            {"channel_count_class_8", 0x3c + shift, 2, "u16 LE"},
            {"identifier_words", 0x48, 8, "u32[] token", true},
            {"identifier_count", 0x50, 2, "u16 LE"},
            {"stream_count", 0x52, 1, "u8"},
            {"record_60_count", 0x5c, 1, "u8"},
            {"records_60", 0x60, 8, "record[16 B] token", true},
            {"stream_records", 0x68, 8, "record[24 B] token", true},
            {"animation_payload", 0x70, 8, "xanimpayload token", true},
            {"auxiliary_78", 0x78, 8, "record[72 B] token", true},
            {"materials", 0x80, 8, "material[] token", true},
            {"material_count", 0x88, 1, "u8"}};
        auto fields = source_words(raw, layout);
        const auto slot = [](auto &values, std::size_t offset) -> DataValue & {
            return std::ranges::find_if(values, [offset](const auto &value) {
                return value.data.encoding->offset == offset;
            })->data;
        };
        const auto words = [&](Position owner,
                               std::size_t offset,
                               std::size_t count,
                               std::size_t stride,
                               DataValue &field,
                               std::span<const SourceWord> row_layout) {
            return source_array(reader,
                owner,
                offset,
                count,
                stride,
                field,
                failure,
                stop,
                [row_layout](Position, auto row, DataValue &value, diagnostics::Failure &) {
                value.value = source_words(row, row_layout);
                return true;
            });
        };
        constexpr SourceWord identifier[] = {{"source_low_word", 0, 4, "u32 LE", true}};
        constexpr SourceWord parameter[] = {
            {"source_low_word", 0, 4, "u32 LE", true}, {"word_04", 4, 4, "u32 LE", true}};
        constexpr SourceWord record[] = {{"source_low_word", 0, 4, "u32 LE", true},
            {"entry_count", 4, 4, "u32 LE"},
            {"entries", 8, 8, "record[8 B] token", true}};
        if (!words(header, 0x48, data_word(raw.subspan(0x50, 2)), 4, slot(fields, 0x48), identifier) ||
            !source_array(reader,
                header,
                0x60,
                raw[0x5c],
                16,
                slot(fields, 0x60),
                failure,
                stop,
                [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
            auto items = source_words(row, record);
            if (!words(at, 8, data_word(row.subspan(4, 4)), 8, slot(items, 8), parameter)) {
                return false;
            }
            value.value = std::move(items);
            return true;
        })) {
            return false;
        }
        constexpr SourceWord stream[] = {{"source_word_08", 8, 8, "resource key or resident span", true},
            {"declared_size", 16, 4, "u32 LE"},
            {"metadata_14", 20, 4, "u32 LE", true}};
        if (!source_array(reader,
                header,
                0x68,
                raw[0x52],
                24,
                slot(fields, 0x68),
                failure,
                stop,
                [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
            auto items = source_words(row, stream);
            const auto word = data_word(row.subspan(8, 8));
            if ((word >> 32) == 0x80000000u) {
                const auto size = static_cast<std::size_t>(data_word(row.subspan(16, 4)));
                std::optional<Position> target;
                if (size && (!reader.resolve(at, 8, size, target, failure) || !target)) {
                    if (failure.code.empty()) {
                        failure = {"input_missing", "Resident animation stream has no local source"};
                    }
                    return false;
                }
                std::vector<std::uint8_t> bytes(size);
                if (target && !reader.original(*target, bytes, failure)) {
                    return false;
                }
                slot(items, 8).value = DataValue::Object{source_range("Resident bytes", 0, bytes)};
                slot(items, 8).summary = asset::DataSymbol{word, {}};
                slot(items, 8).navigation_field = 0;
            }
            value.value = std::move(items);
            return true;
        })) {
            return false;
        }
        constexpr SourceWord auxiliary[] = {{"entry_count", 8, 4, "u32 LE"},
            {"array_10", 16, 8, "u32[] token", true},
            {"array_18", 24, 8, "u64[] token", true},
            {"array_20", 32, 8, "record[12 B] token", true},
            {"array_28", 40, 8, "record[12 B] token", true}};
        constexpr SourceWord u32[] = {{"word", 0, 4, "u32 LE", true}};
        constexpr SourceWord u64[] = {{"word", 0, 8, "u64 LE", true}};
        constexpr SourceWord words12[] = {
            {"word_00", 0, 4, "u32 LE", true}, {"word_04", 4, 4, "u32 LE", true}, {"word_08", 8, 4, "u32 LE", true}};
        if (!source_array(reader,
                header,
                0x78,
                1,
                72,
                slot(fields, 0x78),
                failure,
                stop,
                [&](Position at, auto row, DataValue &value, diagnostics::Failure &) {
            auto items = source_words(row, auxiliary);
            const auto count = static_cast<std::size_t>(data_word(row.subspan(8, 4)));
            if (!words(at, 16, count, 4, slot(items, 16), u32) || !words(at, 24, count, 8, slot(items, 24), u64) ||
                !words(at, 32, count, 12, slot(items, 32), words12) ||
                !words(at, 40, count, 12, slot(items, 40), words12)) {
                return false;
            }
            value.value = std::move(items);
            return true;
        })) {
            return false;
        }
        DataValue payload;
        if (!reader.animation_payload_reference(reader.at(header, 0x70, 8), raw.subspan(0x70, 8), payload, failure)) {
            return false;
        }
        payload.encoding = slot(fields, 0x70).encoding;
        slot(fields, 0x70) = std::move(payload);
        if (!source_array(reader,
                header,
                0x80,
                raw[0x88],
                8,
                slot(fields, 0x80),
                failure,
                stop,
                [&](Position at, auto row, DataValue &value, diagnostics::Failure &issue) {
            return reader.animation_material_reference(at, row, value, issue);
        })) {
            return false;
        }
        output.value = std::move(fields);
        return true;
    }
}
