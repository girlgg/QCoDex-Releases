#pragma once

#include <qcodex/asset/data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 将已核验范围的 FF 有序小端字段读为整数。 */
    inline std::uint64_t data_word(std::span<const std::uint8_t> bytes) {
        std::uint64_t result = 0;
        for (std::size_t index = 0; index < bytes.size(); ++index) {
            result |= std::uint64_t(bytes[index]) << (8 * index);
        }
        return result;
    }

    /// @brief 将提供方核验过的原始序列化范围附在字段值上，偏移相对所属结构。
    inline asset::DataValue with_encoding(
        asset::DataValue value, std::size_t offset, std::string format, std::span<const std::uint8_t> bytes) {
        value.encoding = std::make_shared<asset::DataEncoding>(
            asset::DataEncoding{offset, std::move(format), {bytes.begin(), bytes.end()}});
        return value;
    }

    /// @brief 已知字段之间的有界源字节，保留至查看时展开。
    inline asset::DataField source_range(std::string name, std::size_t offset, std::span<const std::uint8_t> bytes) {
        auto value = with_encoding({asset::DataRawRange{bytes.size()}}, offset, "bytes", bytes);
        value.state = asset::DataFieldState::unknown_bytes;
        if (name == "Bytes") {
            return {"Original byte range", std::move(value), "ui.DataPreview.original_byte_range"};
        }
        return {std::move(name), std::move(value)};
    }

    /// @brief 标记布局填充，保留相对偏移和原始字节。
    inline asset::DataField source_padding(std::size_t offset, std::span<const std::uint8_t> bytes) {
        auto value = with_encoding({asset::DataRawRange{bytes.size(), true}}, offset, "bytes", bytes);
        value.state = asset::DataFieldState::padding;
        return {"Padding", std::move(value)};
    }

    /// @brief 将已定位的对齐间隙作为可逐字节查看的填充字段。
    inline asset::DataField source_alignment_padding(std::size_t offset, std::span<const std::uint8_t> bytes) {
        auto field = source_padding(offset, bytes);
        field.name = "Alignment padding";
        field.label_id = "ui.DataPreview.alignment_padding";
        return field;
    }

    /// @brief 读取小端单精度值，并保留原始编码。
    inline asset::DataField source_float(std::string name, std::span<const std::uint8_t> raw, std::size_t offset) {
        const auto bits = static_cast<std::uint32_t>(data_word(raw));
        return {std::move(name), with_encoding({double(std::bit_cast<float>(bits))}, offset, "f32 LE", raw)};
    }

    /// @brief 有明确原生偏移的整数、序列化槽或对齐间隙。十六进制保留完整位模式。
    struct SourceWord {
        std::string_view name;
        std::size_t offset, width;
        std::string_view format;
        bool hexadecimal = false;
        bool alignment_padding = false;
        bool unknown_use = false;
    };

    /// @brief 按偏移投影已核验的字段，原样保留字段之间的源字节；规格由格式提供方声明。
    inline asset::DataValue::Object source_words(
        std::span<const std::uint8_t> bytes, std::span<const SourceWord> fields, std::size_t base = 0) {
        asset::DataValue::Object result;
        std::size_t end = 0;
        for (const auto &field : fields) {
            if (field.offset < end || field.offset > bytes.size() || field.width > bytes.size() - field.offset) {
                continue;
            }
            if (end < field.offset) {
                result.push_back(source_range("Bytes", base + end, bytes.subspan(end, field.offset - end)));
            }
            const auto raw = bytes.subspan(field.offset, field.width);
            if (field.alignment_padding) {
                result.push_back(source_alignment_padding(base + field.offset, raw));
            } else if (raw.size() > sizeof(std::uint64_t)) {
                auto value = with_encoding(
                    {asset::DataRawRange{raw.size()}}, base + field.offset, std::string(field.format), raw);
                value.state = asset::DataFieldState::unknown_bytes;
                result.push_back({std::string(field.name), std::move(value), {}, asset::DataFieldRole::member});
            } else {
                const auto number = data_word(raw);
                asset::DataValue value =
                    field.hexadecimal ? asset::DataValue{asset::DataSymbol{number, {}}} : asset::DataValue{number};
                if (field.format == "i8" && field.width == 1) {
                    value = asset::DataValue{std::int64_t(std::bit_cast<std::int8_t>(raw.front()))};
                } else if (field.format == "i16 LE" && field.width == 2) {
                    value =
                        asset::DataValue{std::int64_t(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(number)))};
                } else if (field.format == "i32 LE" && field.width == 4) {
                    value =
                        asset::DataValue{std::int64_t(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(number)))};
                } else if (field.format == "f32 LE" && field.width == 4) {
                    value = asset::DataValue{double(std::bit_cast<float>(static_cast<std::uint32_t>(number)))};
                }
                if (field.unknown_use) {
                    value.state = asset::DataFieldState::unknown_use;
                }
                result.push_back({std::string(field.name),
                    with_encoding(std::move(value), base + field.offset, std::string(field.format), raw),
                    {},
                    asset::DataFieldRole::member});
            }
            end = field.offset + field.width;
        }
        if (end < bytes.size()) {
            result.push_back(source_range("Bytes", base + end, bytes.subspan(end)));
        }
        return result;
    }

    /** @brief 按提供方已绑定的本地槽投影数组，保留源 token、逐行字节和结构内偏移。
     * @note NULL 不消费载荷；非空零计数发布空表。读者负责地址解析，失败不替换字段值。
     */
    template<class Reader, class Position, class Project>
    bool source_array(const Reader &reader,
        Position owner,
        std::size_t slot,
        std::size_t count,
        std::size_t stride,
        asset::DataValue &field,
        diagnostics::Failure &failure,
        std::stop_token stop,
        Project project) {
        const auto token = data_word(field.encoding->bytes);
        if (!token) {
            field.value = std::monostate{};
            return true;
        }
        if (!stride || count > std::numeric_limits<std::size_t>::max() / stride) {
            failure = {"invalid_content", "Native array byte extent overflows"};
            return false;
        }
        std::optional<Position> target;
        const auto size = count * stride;
        if (count && (!reader.resolve(owner, slot, size, target, failure) || !target)) {
            if (failure.code.empty()) {
                failure = {"input_missing", "Native array has no bound local source"};
            }
            return false;
        }
        std::vector<std::uint8_t> bytes(size);
        if (target && !reader.original(*target, bytes, failure)) {
            return false;
        }
        asset::DataValue::Array elements;
        elements.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto raw = std::span<const std::uint8_t>(bytes).subspan(index * stride, stride);
            asset::DataValue row;
            if (!project(reader.at(*target, index * stride, stride), raw, row, failure)) {
                return false;
            }
            elements.push_back(with_encoding(std::move(row), index * stride, "native record", raw));
        }
        auto encoding = std::make_shared<asset::DataEncoding>(asset::DataEncoding{0, "array bytes", std::move(bytes)});
        field.value = asset::DataValue::Object{
            {"Elements", {std::move(elements), std::move(encoding)}, {}, asset::DataFieldRole::view}};
        field.summary = asset::DataSymbol{token, {}};
        field.navigation_field = 0;
        return true;
    }
}
