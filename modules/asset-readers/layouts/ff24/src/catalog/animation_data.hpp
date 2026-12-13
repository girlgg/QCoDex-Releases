#pragma once
#include "../native/xanim_layout.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <algorithm>
#include <array>
#include <format>

namespace qcodex::asset_readers::ff24::catalog_detail {
    /** @brief 展开已核验序列化布局的 XAnim 索引、映射、数值描述和根运动，不采样或请求外部流。 */
    template<class Reader>
    bool animation_children(const Reader &reader,
        std::size_t header,
        std::span<const std::uint8_t> root,
        asset::DataValue::Object &fields,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        using asset::DataValue;
        const auto slot = [](auto &values, std::size_t offset) -> DataValue & {
            return std::ranges::find_if(values, [offset](const auto &value) {
                return value.data.encoding->offset == offset;
            })->data;
        };
        const auto words = [&](std::size_t owner,
                               std::size_t offset,
                               std::size_t count,
                               std::size_t stride,
                               DataValue &field,
                               std::span<const SourceWord> layout) {
            return source_array(reader,
                owner,
                offset,
                count,
                stride,
                field,
                failure,
                stop,
                [layout](std::size_t, auto raw, DataValue &value, diagnostics::Failure &) {
                value.value = source_words(raw, layout);
                return true;
            });
        };
        const auto number = [&](std::size_t offset, std::size_t width) {
            return static_cast<std::size_t>(data_word(root.subspan(offset, width)));
        };
        const auto &layouts = reader.memory.animation_layout();
        const auto &record = layouts.root;
        constexpr SourceWord byte[] = {{"value", 0, 1, "u8"}};
        constexpr SourceWord short_word[] = {{"value", 0, 2, "u16 LE"}};
        constexpr SourceWord word[] = {{"word", 0, 4, "u32 LE", true}};
        const auto frame_width = layouts.frame_width(number(record.at("numframes"), 2));
        if (!words(header,
                record.at("frame_indices"),
                number(record.count_at("frame_indices"), 4),
                frame_width,
                slot(fields, record.at("frame_indices")),
                frame_width == 1 ? std::span(byte) : std::span(short_word)) ||
            !words(header,
                record.at("channel_mappings"),
                number(record.at("channel_count"), 2) * number(record.at("mapping_count"), 2),
                2,
                slot(fields, record.at("channel_mappings")),
                short_word) ||
            !words(header,
                record.at("secondary_identifiers"),
                number(record.count_at("secondary_identifiers"), 2),
                4,
                slot(fields, record.at("secondary_identifiers")),
                word) ||
            !words(header,
                record.at("secondary_values"),
                (number(record.at("numframes"), 2) + 1) * number(record.count_at("secondary_identifiers"), 2),
                2,
                slot(fields, record.at("secondary_values")),
                short_word) ||
            !words(header,
                record.at("short_offsets"),
                root[record.count_at("short_offsets")],
                4,
                slot(fields, record.at("short_offsets")),
                word) ||
            !words(header,
                record.at("byte_offsets"),
                root[record.count_at("byte_offsets")],
                4,
                slot(fields, record.at("byte_offsets")),
                word) ||
            !words(header,
                record.at("channel_bitmap"),
                number(record.count_at("channel_bitmap"), 4),
                4,
                slot(fields, record.at("channel_bitmap")),
                word)) {
            return false;
        }
        // 03B1FA40：48 B 描述符的三个独立本地数组；业务目标不按数值轨道名称推断。
        const auto &primary = layouts.primary;
        constexpr SourceWord scalar[] = {{"value", 0, 4, "f32 LE"}};
        if (!source_array(reader,
                header,
                record.at("primary_channels"),
                1,
                primary.size,
                slot(fields, record.at("primary_channels")),
                failure,
                stop,
                [&](std::size_t at, auto raw, DataValue &value, diagnostics::Failure &) {
            auto items = source_words(raw, primary.words);
            if (!words(at,
                    primary.at("words"),
                    data_word(raw.subspan(primary.count_at("words"), 2)),
                    4,
                    slot(items, primary.at("words")),
                    word) ||
                !words(at,
                    primary.at("values"),
                    data_word(raw.subspan(primary.count_at("values"), 2)),
                    4,
                    slot(items, primary.at("values")),
                    scalar) ||
                !words(at,
                    primary.at("samples"),
                    (number(record.at("numframes"), 2) + 1) * data_word(raw.subspan(primary.count_at("samples"), 2)),
                    1,
                    slot(items, primary.at("samples")),
                    byte)) {
                return false;
            }
            value.value = std::move(items);
            return true;
        })) {
            return false;
        }
        const auto &delta = layouts.delta;
        if (!source_array(reader,
                header,
                record.at("delta_tracks"),
                1,
                delta.size,
                slot(fields, record.at("delta_tracks")),
                failure,
                stop,
                [&](std::size_t at, auto raw, DataValue &value, diagnostics::Failure &) {
            auto channels = source_words(raw, delta.words);
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const auto track_slot = delta.at(native::xanim_layout::delta_children[channel]);
                auto &field = slot(channels, track_slot);
                const auto token = data_word(raw.subspan(track_slot, 8));
                if (!token) {
                    field.value = std::monostate{};
                    continue;
                }
                std::optional<std::size_t> target;
                const auto &prefix_layout = layouts.delta_prefix;
                if (!reader.resolve(at, track_slot, prefix_layout.size, target, failure) || !target) {
                    if (failure.code.empty()) {
                        failure = {"input_missing", "XAnim delta track has no local source"};
                    }
                    return false;
                }
                std::vector<std::uint8_t> prefix(prefix_layout.size);
                if (!reader.original(*target, prefix, failure)) {
                    return false;
                }
                const auto last = static_cast<std::size_t>(
                    data_word(std::span(prefix).subspan(prefix_layout.at("last_key_index"), 2)));
                const bool animated = last != layouts.constant_last_key_index;
                const auto &body = layouts.track_body(channel, animated);
                const auto components = channel == 0 ? 3u : channel == 1 ? 2u : 4u;
                const auto width = channel == 0 && prefix[prefix_layout.at("compact_samples")] ? 1u : 2u;
                const auto fixed = prefix_layout.size + body.size;
                const auto extent = fixed + (animated ? (last + 1) * frame_width : 0);
                std::vector<std::uint8_t> bytes(extent);
                if (!reader.original(*target, bytes, failure)) {
                    return false;
                }
                auto layout = prefix_layout.words;
                if (channel != 0 || !animated) {
                    std::erase_if(layout, [](const auto &word) {
                        return word.name == "compact_samples";
                    });
                }
                for (auto word : body.words) {
                    word.offset += prefix_layout.size;
                    layout.push_back(word);
                }
                auto items = source_words(std::span<const std::uint8_t>(bytes).first(fixed), layout);
                if (animated) {
                    std::vector<SourceWord> sample_layout;
                    static constexpr std::string_view names[] = {"value_0", "value_1", "value_2", "value_3"};
                    for (std::size_t n = 0; n < components; ++n) {
                        sample_layout.push_back({names[n],
                            n * width,
                            width,
                            channel != 0     ? "i16 LE"
                                : width == 1 ? "u8"
                                             : "u16 LE"});
                    }
                    const auto sample_slot = prefix_layout.size + body.at("samples");
                    if (!words(*target,
                            sample_slot,
                            last + 1,
                            components * width,
                            slot(items, sample_slot),
                            sample_layout)) {
                        return false;
                    }
                    DataValue::Array frames;
                    for (std::size_t n = 0; n <= last; ++n) {
                        const auto frame =
                            std::span<const std::uint8_t>(bytes).subspan(fixed + n * frame_width, frame_width);
                        frames.push_back(with_encoding(
                            {data_word(frame)}, n * frame_width, frame_width == 1 ? "u8" : "u16 LE", frame));
                    }
                    items.push_back({"frame_indices",
                        with_encoding({std::move(frames)},
                            fixed,
                            "inline frame array",
                            std::span<const std::uint8_t>(bytes).subspan(fixed))});
                }
                field.value = DataValue::Object{{"Track", with_encoding({std::move(items)}, 0, "delta track", bytes)}};
                field.summary = asset::DataSymbol{token, {}};
                field.navigation_field = 0;
            }
            value.value = std::move(channels);
            return true;
        })) {
            return false;
        }
        return true;
    }
}
