#pragma once

#include "structured_data.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <bit>
#include <limits>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /**
     * @brief 投影 FF24 与 FF25 已核验的 SFX 主规则和次级记录。
     * @param[in] ff24_field_names 保留 FF24 的字段名称。FF25 使用已确认的指标名称与毫秒单位。
     * @param[out] partial 成功时仅在本资产存在以原始字节保留的次级记录时置真。
     * @note 原始字节和有界位置由所属格式提供。引用只消费调用者已核验的目录绑定。
     */
    template<class Access, class Position>
    bool physics_sfx_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> raw_header,
        bool ff24_field_names,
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
        DataValue::Object groups;
        bool has_raw_records = false;
        for (const auto &group : {std::pair{"primary", true}, std::pair{"secondary", false}}) {
            const auto &[name, primary] = group;
            const auto offset = primary ? 0u : 8u;
            const auto header_size = primary ? 24u : 16u;
            const auto count_offset = primary ? 8u : 0u;
            const auto records_offset = primary ? 16u : 8u;
            const auto stride = primary ? 72u : 40u;
            const auto root_slot = std::span(raw_root).subspan(offset, 8);
            std::optional<Position> block;
            if (!reader.resolve(*root, offset, header_size, block, failure)) {
                return false;
            }
            if (!block) {
                groups.push_back({name, with_encoding({}, offset, "presence token", root_slot)});
                continue;
            }
            std::array<std::uint8_t, 24> raw_block;
            const auto bytes = std::span(raw_block).first(header_size);
            if (!reader.original(*block, bytes, failure)) {
                return false;
            }
            const auto count_bytes = bytes.subspan(count_offset, 4);
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(count_bytes)));
            const auto records_slot = bytes.subspan(records_offset, 8);
            if (data_word(records_slot) &&
                (count < 0 || static_cast<std::uint64_t>(count) > std::numeric_limits<std::size_t>::max() / stride)) {
                failure = {"invalid_content", "Physics SFX array count exceeds its source range"};
                return false;
            }
            const auto rows = data_word(records_slot) ? static_cast<std::size_t>(count) : 0;
            std::optional<Position> records;
            if (!reader.resolve(*block, records_offset, rows * stride, records, failure)) {
                return false;
            }

            DataValue::Object block_fields;
            if (primary) {
                const auto limit = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(bytes.first(4))));
                block_fields.push_back(
                    {"per_body_quota", with_encoding({std::int64_t(limit)}, 0, "i32 LE", bytes.first(4))});
                const auto threshold_name = ff24_field_names ? "elapsed_threshold" : "elapsed_threshold_ms";
                block_fields.push_back(source_float(threshold_name, bytes.subspan(4, 4), 4));
            }
            block_fields.push_back(
                {"record_count", with_encoding({std::int64_t(count)}, count_offset, "i32 LE", count_bytes)});
            // 三侧加载器从 4 B 计数跨过这段填充，在下一处 8 B 边界读取记录槽。
            const auto padding_offset = count_offset + count_bytes.size();
            const auto padding = bytes.subspan(padding_offset, records_offset - padding_offset);
            block_fields.push_back(source_padding(padding_offset, padding));
            DataValue array;
            if (records) {
                auto table = std::make_shared<asset::DataTable>();
                table->rows = rows;
                table->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
                if (primary) {
                    table->columns.insert(table->columns.begin() + 1, {"materialsfxtable", {}, {}});
                }
                for (std::size_t index = 0; index < rows; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::array<std::uint8_t, 72> buffer;
                    const auto row_bytes = std::span(buffer).first(stride);
                    const auto row = reader.at(*records, index * stride, stride);
                    if (!reader.original(row, row_bytes, failure)) {
                        return false;
                    }
                    if (primary) {
                        DataValue reference;
                        if (!reader.material_reference(row, row_bytes.first(8), reference, failure)) {
                            return false;
                        }
                        table->columns[1].values.push_back(std::move(reference));
                    }
                    DataValue::Object row_fields;
                    if (primary) {
                        constexpr const char *ff24_metrics[] = {"metric_a_min",
                            "metric_a_ramp_start",
                            "metric_a_ramp_end",
                            "metric_a_max",
                            "metric_b_min",
                            "metric_b_ramp_start",
                            "metric_b_ramp_end",
                            "metric_b_max"};
                        // FF25 碰撞消费者 MP RVA 0x0A570540、SP RVA 0x0A3F8680。
                        // 入射角阈值按源值展示，低段判定中的倍率属于运行时计算。
                        constexpr const char *ff25_metrics[] = {"relative_contact_speed_min",
                            "relative_contact_speed_ramp_start",
                            "relative_contact_speed_ramp_end",
                            "relative_contact_speed_max",
                            "incidence_angle_min",
                            "incidence_angle_ramp_start",
                            "incidence_angle_ramp_end",
                            "incidence_angle_max"};
                        const auto &metrics = ff24_field_names ? ff24_metrics : ff25_metrics;
                        const char *names[] = {metrics[0],
                            metrics[1],
                            metrics[2],
                            metrics[3],
                            "pitch_a_lower_endpoint_semitones",
                            "pitch_a_upper_endpoint_semitones",
                            "volume_a_lower_endpoint_db",
                            "volume_a_upper_endpoint_db",
                            metrics[4],
                            metrics[5],
                            metrics[6],
                            metrics[7],
                            "pitch_b_lower_endpoint_semitones",
                            "pitch_b_upper_endpoint_semitones",
                            "volume_b_lower_endpoint_db",
                            "volume_b_upper_endpoint_db"};
                        for (std::size_t field = 0; field < std::size(names); ++field) {
                            const auto at = 8 + field * 4;
                            row_fields.push_back(source_float(names[field], row_bytes.subspan(at, 4), at));
                        }
                    } else {
                        row_fields.push_back(source_range("Bytes", 0, row_bytes));
                        has_raw_records = true;
                    }
                    table->columns.front().values.push_back({std::uint64_t(index)});
                    table->columns.back().values.push_back({std::move(row_fields)});
                }
                array.value = std::shared_ptr<const asset::DataTable>(std::move(table));
            }
            block_fields.push_back(
                {"records", with_encoding(std::move(array), records_offset, "presence token", records_slot)});
            groups.push_back({name, with_encoding({std::move(block_fields)}, offset, "presence token", root_slot)});
        }
        fields[1].data.value = std::move(groups);
        output.value = std::move(fields);
        partial = has_raw_records;
        return true;
    }
}
