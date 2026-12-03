#pragma once

#include "structured_data.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <bit>
#include <limits>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 投影已核验来源的视觉事件规则。读取器负责解释字段、解析类型槽和核验目标来源。
    /// @param[out] partial 成功时指示是否存在仅能以原始 token 显示的非空次规则字符串槽。
    template<class Access, class Position>
    bool physics_vfx_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> raw_header,
        asset::DataValue &output,
        bool &partial,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using asset::DataValue;
        constexpr SourceWord header_words[] = {
            {"registered_asset_key", 0, 8, "u64 LE", true}, {"event_rules", 8, 8, "presence token", true}};
        auto fields = source_words(raw_header, header_words);
        std::optional<Position> root;
        if (!reader.resolve(header, 8, 16, root, failure)) {
            return false;
        }
        if (!root) {
            fields[1].data.value = std::monostate{};
            output.value = std::move(fields);
            partial = false;
            return true;
        }
        std::array<std::uint8_t, 16> raw_root;
        if (!reader.original(*root, raw_root, failure)) {
            return false;
        }
        constexpr struct {
            const char *name;
            std::size_t slot, header_size, count_offset, rows_offset, stride;
            bool primary;
        } groups[] = {{"primary", 0, 24, 8, 16, 32, true}, {"secondary", 8, 16, 0, 8, 16, false}};
        DataValue::Object rules;
        bool has_unread_string = false;
        for (const auto &group : groups) {
            const auto root_slot = std::span(raw_root).subspan(group.slot, 8);
            std::optional<Position> block;
            if (!reader.resolve(*root, group.slot, group.header_size, block, failure)) {
                return false;
            }
            if (!block) {
                rules.push_back({group.name, with_encoding({}, group.slot, "presence token", root_slot)});
                continue;
            }
            std::array<std::uint8_t, 24> raw_block;
            const auto bytes = std::span(raw_block).first(group.header_size);
            if (!reader.original(*block, bytes, failure)) {
                return false;
            }
            const auto count_bytes = bytes.subspan(group.count_offset, 4);
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(count_bytes)));
            const auto rows_slot = bytes.subspan(group.rows_offset, 8);
            const bool present = data_word(rows_slot) != 0;
            if (present &&
                (count < 0 ||
                    static_cast<std::uint64_t>(count) > std::numeric_limits<std::size_t>::max() / group.stride)) {
                failure = {"invalid_content", "Physics VFX array count exceeds its source range"};
                return false;
            }
            const auto rows = present ? static_cast<std::size_t>(count) : 0;
            std::optional<Position> records;
            if (!reader.resolve(*block, group.rows_offset, rows * group.stride, records, failure)) {
                return false;
            }

            DataValue::Object block_fields;
            if (group.primary) {
                // 三侧碰撞消费者使用带符号配额和游戏时钟毫秒差。
                const auto quota_bytes = bytes.first(4);
                const auto quota = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(quota_bytes)));
                block_fields.push_back(
                    {"per_body_quota", with_encoding({std::int64_t(quota)}, 0, "i32 LE", quota_bytes)});
                block_fields.push_back(source_float("elapsed_threshold_ms", bytes.subspan(4, 4), 4));
            }
            block_fields.push_back(
                {"record_count", with_encoding({std::int64_t(count)}, group.count_offset, "i32 LE", count_bytes)});
            // 两种规则头都在 i32 计数后填充至 8 字节对齐的记录数组槽。
            const auto padding_offset = group.count_offset + count_bytes.size();
            const auto padding = bytes.subspan(padding_offset, group.rows_offset - padding_offset);
            block_fields.push_back(source_padding(padding_offset, padding));
            DataValue array;
            if (records) {
                auto table = std::make_shared<asset::DataTable>();
                table->rows = rows;
                table->columns = {
                    {"Index", {}, {}}, {group.primary ? reader.target_type() : "String", {}, {}}, {"Fields", {}, {}}};
                for (std::size_t index = 0; index < rows; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = reader.at(*records, index * group.stride, group.stride);
                    std::array<std::uint8_t, 32> raw_row;
                    const auto row_bytes = std::span(raw_row).first(group.stride);
                    if (!reader.original(row, row_bytes, failure)) {
                        return false;
                    }
                    DataValue slot;
                    DataValue::Object row_fields;
                    if (group.primary) {
                        if (!reader.effect_reference(row, row_bytes.first(8), slot, failure)) {
                            return false;
                        }
                        const auto reference_bytes = row_bytes.first(8);
                        row_fields.push_back({"effect_reference_token",
                            {asset::DataSymbol{data_word(reference_bytes), {}}, slot.encoding}});
                        // 源阈值直接与碰撞上下文的速度（乘 32）和入射角（弧度）比较。
                        constexpr const char *names[] = {"relative_contact_speed_min",
                            "relative_contact_speed_max",
                            "incidence_angle_min",
                            "incidence_angle_max"};
                        for (std::size_t field = 0; field < std::size(names); ++field) {
                            const auto offset = 8 + field * 4;
                            row_fields.push_back(source_float(names[field], row_bytes.subspan(offset, 4), offset));
                        }
                        // 已追踪的选行和提交路径只使用前 24 B。尾部按布局填充保留。
                        row_fields.push_back(source_padding(0x18, row_bytes.subspan(0x18)));
                    } else {
                        std::string text;
                        bool bound;
                        if (!reader.string(row, 0, text, bound, failure)) {
                            return false;
                        }
                        const auto token = data_word(row_bytes.first(8));
                        if (bound) {
                            slot.value = std::move(text);
                        } else if (token) {
                            slot.value = asset::DataSymbol{token, {}};
                            has_unread_string = true;
                        }
                        slot = with_encoding(std::move(slot), 0, "CString token", row_bytes.first(8));
                        // 原生加载器逐行修复首个 CString 槽。尾部按布局填充保留。
                        row_fields.push_back(source_padding(0x08, row_bytes.subspan(0x08)));
                    }
                    table->columns[0].values.push_back({std::uint64_t(index)});
                    table->columns[1].values.push_back(std::move(slot));
                    table->columns[2].values.push_back({std::move(row_fields)});
                }
                array.value = std::shared_ptr<const asset::DataTable>(std::move(table));
            }
            block_fields.push_back(
                {"records", with_encoding(std::move(array), group.rows_offset, "presence token", rows_slot)});
            rules.push_back(
                {group.name, with_encoding({std::move(block_fields)}, group.slot, "presence token", root_slot)});
        }
        fields[1].data.value = std::move(rules);
        output.value = std::move(fields);
        partial = has_unread_string;
        return true;
    }
}
