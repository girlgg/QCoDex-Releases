#pragma once

#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/asset/record.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 按提供方已核验的 ComMap 行尺寸汇总原灯光类型和强度。
     * @note rows 已校验为完整行。结果保留源字段分布，运行时灯光需另选环境行并绑定其余输入。
     */
    inline asset::RecordField common_map_light_table_field(std::span<const std::uint8_t> rows,
        std::uint32_t pointer_offset,
        std::size_t stride,
        std::size_t type_offset,
        std::size_t intensity_offset) {
        std::array<std::uint32_t, 5> types{};
        std::uint32_t positive = 0, zero = 0, nonfinite = 0;
        for (std::size_t offset = 0; offset < rows.size(); offset += stride) {
            const auto row = rows.subspan(offset, stride);
            ++types[std::min<std::size_t>(row[type_offset], types.size() - 1)];
            const auto intensity =
                std::bit_cast<float>(static_cast<std::uint32_t>(data_word(row.subspan(intensity_offset, 4))));
            nonfinite += !std::isfinite(intensity);
            positive += std::isfinite(intensity) && intensity > 0.0f;
            zero += intensity == 0.0f;
        }
        return {pointer_offset,
            8,
            "com_map_authored_light_table",
            std::format("rows={}, type_0={}, type_1={}, type_2={}, type_3={}, other={}, positive_intensity={}, "
                        "zero_intensity={}, nonfinite_intensity={}",
                rows.size() / stride,
                types[0],
                types[1],
                types[2],
                types[3],
                types[4],
                positive,
                zero,
                nonfinite)};
    }

    /** @brief 读出 FF24/FF25 回退探针的原始 29 个小端半精度字，保留原位模式。 */
    inline std::array<std::uint16_t, 29> fallback_probe_words(std::span<const std::uint8_t, 58> bytes) {
        std::array<std::uint16_t, 29> words{};
        for (std::size_t index = 0; index < words.size(); ++index) {
            words[index] = static_cast<std::uint16_t>(data_word(bytes.subspan(index * 2, 2)));
        }
        return words;
    }

    /** @brief 汇总原地图回退探针的 29 个 binary16 字段。偏移相对其所在记录。 */
    inline asset::RecordField fallback_probe_field(
        std::span<const std::uint8_t, 58> bytes, std::uint32_t offset, std::string role, std::string row) {
        unsigned int nonzero = 0, nonfinite = 0;
        for (const auto value : fallback_probe_words(bytes)) {
            nonzero += (value & 0x7fffu) != 0;
            nonfinite += (value & 0x7c00u) == 0x7c00u;
        }
        return {offset,
            58,
            std::move(role),
            std::format("{}, nonzero_half_lanes={}, nonfinite_half_lanes={}", row, nonzero, nonfinite)};
    }

    /// @brief 显示已核验的结构字节和源坐标；位置缺失时保留结构内偏移。
    inline asset::DataValue located(asset::DataValue value, std::optional<asset::DataPosition> position) {
        if (position && value.encoding) {
            auto encoding = std::make_shared<asset::DataEncoding>(*value.encoding);
            encoding->position = position;
            value.encoding = std::move(encoding);
        }
        return value;
    }

    /// @brief 将结构内字段偏移映射到已经核验的同一源范围。
    inline void locate_fields(asset::DataValue::Object &fields, std::optional<asset::DataPosition> origin) {
        if (!origin) {
            return;
        }
        for (auto &field : fields) {
            if (field.data.encoding && field.data.encoding->offset) {
                auto position = *origin;
                position.offset += *field.data.encoding->offset;
                field.data = located(std::move(field.data), position);
            }
        }
    }

    /// @brief 按格式绑定访问已读取的记录，不重复解释序列化指针或维护独立游标。
    template<class Access, class Position> struct NativeData {
        const Access &source;
        Position base;

        asset::DataValue::Object fields(std::span<const std::uint8_t> raw, std::span<const SourceWord> layout) const {
            auto result = source_words(raw, layout);
            locate_fields(result, source.position(base));
            return result;
        }

        /// @brief 按所属格式的已绑定槽读取定长结构或定长元素，读的是重定位前的字节。
        bool read(std::size_t offset, std::span<std::uint8_t> raw, diagnostics::Failure &failure) const {
            return source.original(source.at(base, offset, raw.size()), raw, failure);
        }

        /// @brief 从已读取结构选取槽，保留 token；局部失败可与已知范围中的后续字段一起显示。
        bool target(asset::DataValue &slot,
            std::size_t size,
            std::optional<Position> &out,
            diagnostics::Failure &failure) const {
            const auto &encoding = *slot.encoding;
            if (!data_word(encoding.bytes)) {
                slot.value = std::monostate{};
                slot.state = asset::DataFieldState::empty_reference;
                return true;
            }
            diagnostics::Failure issue;
            if (!source.resolve(base, *encoding.offset, size, out, issue)) {
                if (issue.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(issue);
                    return false;
                }
                slot.state = asset::DataFieldState::read_failed;
                slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
            } else if (!out) {
                slot.state = asset::DataFieldState::unbound_reference;
            }
            return true;
        }

        /// @brief 用原生计数和元素宽度读取行，成员解释仍归所属格式声明。
        template<class Project>
        bool array(asset::DataValue &slot,
            std::size_t count,
            std::size_t stride,
            std::stop_token stop,
            diagnostics::Failure &failure,
            Project project,
            std::optional<asset::DataReadRule> rule = {}) const {
            if (!stride || count > std::numeric_limits<std::size_t>::max() / stride) {
                failure = {"invalid_content", "Native array byte extent overflows"};
                return false;
            }
            std::optional<Position> bound;
            if (!target(slot, count * stride, bound, failure)) {
                return false;
            }
            if (rule) {
                rule->count = count;
                rule->stride = stride;
                if (bound) {
                    rule->target = source.position(*bound);
                    if (rule->target) {
                        rule->stream = rule->target->stream;
                    }
                }
                slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(*rule));
            }
            if (!bound) {
                return true;
            }
            asset::DataValue::Array result;
            result.reserve(count);
            constexpr std::size_t page_bytes = 64 * 1024;
            const auto page_rows = std::min(count, std::max<std::size_t>(1, page_bytes / stride));
            std::vector<std::uint8_t> raw(page_rows * stride);
            for (std::size_t first = 0; first < count;) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto rows = std::min(page_rows, count - first);
                const auto page = std::span(raw).first(rows * stride);
                diagnostics::Failure page_failure;
                const auto page_at = source.at(*bound, first * stride, page.size());
                const bool contiguous = source.original(page_at, page, page_failure);
                if (!contiguous && (rows == 1 || page_failure.code != "invalid_content")) {
                    failure = std::move(page_failure);
                    return false;
                }
                // 逻辑数组可以跨越多个原始范围。整页无法映射时逐行核验原位置。
                for (std::size_t row = 0; row < rows; ++row) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto offset = (first + row) * stride;
                    const auto at = source.at(*bound, offset, stride);
                    const auto bytes = page.subspan(row * stride, stride);
                    asset::DataValue value;
                    if ((!contiguous && !source.original(at, bytes, failure)) ||
                        !project(NativeData{source, at}, std::span<const std::uint8_t>(bytes), value, failure)) {
                        return false;
                    }
                    if (!value.encoding) {
                        value = with_encoding(std::move(value), offset, "native element", bytes);
                    }
                    result.push_back(located(std::move(value), source.position(at)));
                }
                first += rows;
            }
            slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
            slot.value = std::move(result);
            return true;
        }
    };

    /// @brief 取得已声明且已读取的字段槽。
    inline asset::DataValue &native_slot(asset::DataValue::Object &fields, std::size_t offset) {
        return std::ranges::find_if(fields, [offset](const asset::DataField &field) {
            return field.data.encoding->offset == offset;
        })->data;
    }
}
