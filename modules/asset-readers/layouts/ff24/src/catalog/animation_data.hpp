#pragma once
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
        constexpr SourceWord byte[] = {{"value", 0, 1, "u8"}};
        constexpr SourceWord short_word[] = {{"value", 0, 2, "u16 LE"}};
        constexpr SourceWord word[] = {{"word", 0, 4, "u32 LE", true}};
        const auto frame_width = number(0x56, 2) < 256 ? 1u : 2u;
        if (!words(header,
                0x10,
                number(0x40, 4),
                frame_width,
                slot(fields, 0x10),
                frame_width == 1 ? std::span(byte) : std::span(short_word)) ||
            !words(header, 0x30, number(0x58, 2) * number(0x5a, 2), 2, slot(fields, 0x30), short_word) ||
            !words(header, 0x78, number(0x76, 2), 4, slot(fields, 0x78), word) ||
            !words(header, 0x80, (number(0x56, 2) + 1) * number(0x76, 2), 2, slot(fields, 0x80), short_word) ||
            !words(header, 0x98, root[0xac], 4, slot(fields, 0x98), word) ||
            !words(header, 0xa0, root[0xac], 4, slot(fields, 0xa0), word) ||
            !words(header, 0xb0, number(0xb8, 4), 4, slot(fields, 0xb0), word)) {
            return false;
        }
        // 03B1FA40：48 B 描述符的三个独立本地数组；业务目标不按数值轨道名称推断。
        constexpr SourceWord primary[] = {{"words", 0, 8, "u32[] token", true},
            {"values", 8, 8, "f32[] token", true},
            {"samples", 16, 8, "u8[] token", true},
            {"word_count", 42, 2, "u16 LE"},
            {"value_count", 44, 2, "u16 LE"},
            {"sample_columns", 46, 2, "u16 LE"}};
        constexpr SourceWord scalar[] = {{"value", 0, 4, "f32 LE"}};
        if (!source_array(reader,
                header,
                0x28,
                1,
                48,
                slot(fields, 0x28),
                failure,
                stop,
                [&](std::size_t at, auto raw, DataValue &value, diagnostics::Failure &) {
            auto items = source_words(raw, primary);
            if (!words(at, 0, data_word(raw.subspan(42, 2)), 4, slot(items, 0), word) ||
                !words(at, 8, data_word(raw.subspan(44, 2)), 4, slot(items, 8), scalar) ||
                !words(at, 16, (number(0x56, 2) + 1) * data_word(raw.subspan(46, 2)), 1, slot(items, 16), byte)) {
                return false;
            }
            value.value = std::move(items);
            return true;
        })) {
            return false;
        }
        constexpr SourceWord delta[] = {{"translation", 0, 8, "presence token", true},
            {"rotation_2d", 8, 8, "presence token", true},
            {"rotation_3d", 16, 8, "presence token", true}};
        if (!source_array(reader,
                header,
                0x20,
                1,
                24,
                slot(fields, 0x20),
                failure,
                stop,
                [&](std::size_t at, auto raw, DataValue &value, diagnostics::Failure &) {
            auto channels = source_words(raw, delta);
            for (std::size_t channel = 0; channel < 3; ++channel) {
                auto &field = slot(channels, channel * 8);
                const auto token = data_word(raw.subspan(channel * 8, 8));
                if (!token) {
                    field.value = std::monostate{};
                    continue;
                }
                std::optional<std::size_t> target;
                if (!reader.resolve(at, channel * 8, 8, target, failure) || !target) {
                    if (failure.code.empty()) {
                        failure = {"input_missing", "XAnim delta track has no local source"};
                    }
                    return false;
                }
                std::array<std::uint8_t, 8> prefix;
                if (!reader.original(*target, prefix, failure)) {
                    return false;
                }
                const auto last = static_cast<std::size_t>(data_word(std::span(prefix).first(2)));
                const bool animated = last != 0;
                const auto components = channel == 0 ? 3u : channel == 1 ? 2u : 4u;
                const auto width = channel == 0 ? (animated ? (prefix[2] ? 1u : 2u) : 4u) : 2u;
                const std::size_t fixed = animated ? (channel == 0 ? 40 : 16) : 8 + components * width;
                const auto extent = fixed + (animated ? (last + 1) * frame_width : 0);
                std::vector<std::uint8_t> bytes(extent);
                if (!reader.original(*target, bytes, failure)) {
                    return false;
                }
                std::vector<SourceWord> layout{{"last_key_index", 0, 2, "u16 LE"}};
                if (channel == 0 && animated) {
                    layout.push_back({"compact_samples", 2, 1, "u8"});
                    static constexpr std::string_view names[] = {
                        "mins_x", "mins_y", "mins_z", "scale_x", "scale_y", "scale_z"};
                    for (std::size_t n = 0; n < 6; ++n) {
                        layout.push_back({names[n], 8 + n * 4, 4, "f32 LE"});
                    }
                }
                if (animated) {
                    layout.push_back({"samples", channel == 0 ? 32u : 8u, 8, "sample array token", true});
                } else {
                    static constexpr std::string_view names[] = {"value_0", "value_1", "value_2", "value_3"};
                    for (std::size_t n = 0; n < components; ++n) {
                        layout.push_back({names[n], 8 + n * width, width, channel == 0 ? "f32 LE" : "i16 LE"});
                    }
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
                    const auto sample_slot = channel == 0 ? 32u : 8u;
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
