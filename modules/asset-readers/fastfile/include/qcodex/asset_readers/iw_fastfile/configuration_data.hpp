#pragma once
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <format>
#include <cmath>
#include <algorithm>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 由对应布局声明的值字典元素宽度（字节）和解释方式。
    struct CellLayout {
        std::size_t width;
        std::string_view encoding;
    };

    /** @brief 根据已绑定数组生成单元格字典，保留三组原始索引与辅助字。未知列不伪造空值。 */
    template<class Reader, class View, class Decode>
    bool read_table(const Reader &reader,
        View header,
        const RecordLayout &root,
        const RecordLayout &column,
        std::string_view field,
        std::string_view display,
        std::size_t index_stride,
        std::size_t aux_stride,
        Decode decode,
        asset::DataValue &output,
        bool &partial,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using Span = std::span<const std::uint8_t>;
        const auto invalid = [&](std::string what) {
            failure = {"invalid_content", "StringTable: " + what};
            return false;
        };
        Span bytes;
        if (!reader.bytes(header, 0, root.size, bytes, failure)) {
            return false;
        }
        const auto cols = data_word(bytes.subspan(root.count_at(field), 4));
        const auto rows = data_word(bytes.subspan(root.at("row_count"), 4));
        const auto extra = data_word(bytes.subspan(root.count_at("auxiliary"), 4));
        if (cols > INT32_MAX || rows > UINT16_MAX || extra > INT32_MAX || index_stride != 2 || aux_stride != 8) {
            return invalid("invalid dimensions or stride");
        }
        std::optional<View> base, aux;
        if (!reader.resolve(header, root.at(field), cols * column.size, base, failure) ||
            !reader.resolve(header, root.at("auxiliary"), extra * aux_stride, aux, failure)) {
            return false;
        }
        if ((cols && !base) || (extra && !aux)) {
            return invalid("missing column or auxiliary storage");
        }
        auto storage = std::make_shared<asset::StringTableStorage>();
        auto table = std::make_shared<asset::DataTable>();
        table->rows = rows;
        if (extra) {
            if (!reader.bytes(*aux, 0, extra * aux_stride, bytes, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < extra; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                storage->auxiliary.push_back(data_word(bytes.subspan(i * aux_stride, aux_stride)));
            }
        }
        for (std::size_t c = 0; c < cols; ++c) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto view = reader.at(*base, c * column.size, column.size);
            if (!reader.bytes(view, 0, column.size, bytes, failure)) {
                return false;
            }
            auto &native = storage->columns.emplace_back();
            native.tag = bytes[column.at("tag")];
            const auto layout = decode(native.tag);
            native.encoding = layout.encoding;
            auto &col = table->columns.emplace_back();
            col.name = std::format("[{}]", c);
            const auto count = data_word(bytes.subspan(column.count_at("values"), 2));
            constexpr std::string_view names[] = {"indices_0", "indices_1", "indices_2"};
            for (std::size_t n = 0; n < 3; ++n) {
                auto name = names[n];
                const auto size = data_word(bytes.subspan(column.count_at(name), 2));
                std::optional<View> target;
                if (!reader.resolve(view, column.at(name), size * index_stride, target, failure)) {
                    return false;
                }
                if (!target) {
                    continue;
                }
                auto &indices = native.indices[n].emplace();
                Span words;
                if (size && !reader.bytes(*target, 0, size * index_stride, words, failure)) {
                    return false;
                }
                indices.reserve(size);
                for (std::size_t i = 0; i < size; ++i) {
                    indices.push_back(static_cast<std::uint16_t>(data_word(words.subspan(i * index_stride, 2))));
                }
                if (name == display && size >= rows) {
                    col.indices.assign(indices.begin(), indices.begin() + rows);
                }
            }
            if (col.indices.size() != rows || std::ranges::any_of(col.indices, [&](auto index) {
                return index >= count;
            })) {
                return invalid(std::format("column {} has missing or invalid cell indices", c));
            }
            if (layout.encoding == "unknown") {
                partial = true;
            }
            std::optional<View> values;
            if (!reader.resolve(view, column.at("values"), count * layout.width, values, failure)) {
                return false;
            }
            if (count && !values) {
                return invalid(std::format("column {} has no dictionary", c));
            }
            Span raw;
            if (count && !reader.bytes(*values, 0, count * layout.width, raw, failure)) {
                return false;
            }
            col.values.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = i * layout.width;
                auto &v = col.values.emplace_back();
                auto word = data_word(raw.subspan(offset, layout.width));
                if (layout.encoding == "string" || layout.encoding == "unknown") {
                    bool present = false;
                    std::string text;
                    if (!reader.string(*values, offset, text, present, failure)) {
                        return false;
                    }
                    if (present) {
                        v.value = std::move(text);
                    }
                } else if (layout.encoding == "i64") {
                    v.value = std::bit_cast<std::int64_t>(word);
                } else if (layout.encoding == "f32") {
                    const auto real = std::bit_cast<float>(static_cast<std::uint32_t>(word));
                    if (std::isfinite(real)) {
                        v.value = double(real);
                    } else {
                        v.value = asset::DataSymbol{word, {}};
                    }
                } else if (layout.encoding == "bool") {
                    v.value = word != 0;
                } else {
                    v.value = asset::DataSymbol{word, {}};
                }
            }
        }
        table->storage = std::move(storage);
        output.value = std::shared_ptr<const asset::DataTable>(std::move(table));
        return true;
    }
}
