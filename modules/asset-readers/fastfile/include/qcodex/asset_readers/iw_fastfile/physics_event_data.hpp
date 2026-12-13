#pragma once

#include "physics_event_layout.hpp"
#include "native_data.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <limits>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 从本次选定的声／视觉规则布局投影物理事件，引用通过所属格式的真实绑定解析。 */
    template<class Access, class Position>
    bool physics_event_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> raw_header,
        const PhysicsEventLayouts &layout,
        bool visual,
        asset::DataValue &output,
        bool &partial,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using asset::DataValue;
        auto fields = source_words(raw_header, layout.root.words);
        const auto graph_slot = layout.root.at("event_rules");
        auto &graph_field = native_slot(fields, graph_slot);
        std::optional<Position> graph;
        if (!reader.resolve(header, graph_slot, layout.graph.size, graph, failure)) {
            return false;
        }
        partial = false;
        if (!graph) {
            graph_field.value = std::monostate{};
            output.value = std::move(fields);
            return true;
        }

        std::vector<std::uint8_t> graph_bytes(layout.graph.size);
        if (!reader.original(*graph, graph_bytes, failure)) {
            return false;
        }
        auto groups = source_words(graph_bytes, layout.graph.words);
        for (const auto step : layout.graph.read_order) {
            const bool primary = step == 0;
            const auto &block_layout = primary ? layout.primary : layout.secondary;
            const auto &row_layout = layout.rows(visual, primary);
            const auto group_slot = layout.graph.at(event_graph_children[step]);
            auto &group_field = native_slot(groups, group_slot);
            std::optional<Position> block;
            if (!reader.resolve(*graph, group_slot, block_layout.size, block, failure)) {
                return false;
            }
            if (!block) {
                group_field.value = std::monostate{};
                continue;
            }

            std::vector<std::uint8_t> block_bytes(block_layout.size);
            if (!reader.original(*block, block_bytes, failure)) {
                return false;
            }
            auto block_fields = source_words(block_bytes, block_layout.words);
            if (primary && !visual) {
                const auto elapsed = std::ranges::find(block_fields, "elapsed_threshold_ms", &asset::DataField::name);
                elapsed->name = layout.sound_elapsed_label;
            }
            const auto count_at = block_layout.count_at("records");
            const auto record_slot = block_layout.at("records");
            auto &records_field = native_slot(block_fields, record_slot);
            const auto bytes = std::span(block_bytes);
            const auto count =
                std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(bytes.subspan(count_at, 4))));
            const bool present = data_word(bytes.subspan(record_slot, 8)) != 0;
            if (present &&
                (count < 0 ||
                    static_cast<std::size_t>(count) > std::numeric_limits<std::size_t>::max() / row_layout.size)) {
                failure = {"invalid_content",
                    visual ? "Physics VFX array count exceeds its source range"
                           : "Physics SFX array count exceeds its source range"};
                return false;
            }
            const auto rows = present ? static_cast<std::size_t>(count) : 0;
            std::optional<Position> records;
            if (!reader.resolve(*block, record_slot, rows * row_layout.size, records, failure)) {
                return false;
            }
            if (!records) {
                records_field.value = std::monostate{};
                group_field.value = std::move(block_fields);
                continue;
            }
            auto table = std::make_shared<asset::DataTable>();
            table->rows = rows;
            table->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
            if (primary || visual) {
                table->columns.insert(table->columns.begin() + 1,
                    {visual ? (primary ? reader.target_type() : "String") : "materialsfxtable", {}, {}});
            }
            std::vector<std::uint8_t> buffer(row_layout.size);
            for (std::size_t index = 0; index < rows; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = reader.at(*records, index * row_layout.size, row_layout.size);
                if (!reader.original(row, buffer, failure)) {
                    return false;
                }
                const auto row_bytes = std::span(buffer);
                auto row_fields = source_words(row_bytes, row_layout.words);
                if (primary) {
                    const auto target_at = row_layout.at("target");
                    const auto target = reader.at(row, target_at, 8);
                    const auto token = row_bytes.subspan(target_at, 8);
                    DataValue reference;
                    if (!(visual ? reader.effect_reference(target, token, reference, failure)
                                 : reader.material_reference(target, token, reference, failure))) {
                        return false;
                    }
                    if (visual) {
                        auto field = std::ranges::find(row_fields, "target", &asset::DataField::name);
                        field->name = "effect_reference_token";
                        field->data = {asset::DataSymbol{data_word(token), {}}, reference.encoding};
                    } else {
                        std::erase_if(row_fields, [](const auto &field) {
                            return field.name == "target";
                        });
                    }
                    table->columns[1].values.push_back(std::move(reference));
                } else if (visual) {
                    const auto offset = row_layout.at("value");
                    const auto bytes = row_bytes.subspan(offset, 8);
                    const auto token = data_word(bytes);
                    std::string value;
                    bool bound;
                    if (!reader.string(row, offset, value, bound, failure)) {
                        return false;
                    }
                    DataValue slot;
                    if (bound) {
                        slot.value = std::move(value);
                    } else if (token) {
                        slot.value = asset::DataSymbol{token, {}};
                        partial = true;
                    }
                    table->columns[1].values.push_back(with_encoding(std::move(slot), offset, "CString token", bytes));
                    std::erase_if(row_fields, [](const auto &field) {
                        return field.name == "value";
                    });
                } else {
                    partial = true;
                }
                table->columns.front().values.push_back({std::uint64_t(index)});
                table->columns.back().values.push_back({std::move(row_fields)});
            }
            records_field.value = std::shared_ptr<const asset::DataTable>(std::move(table));
            group_field.value = std::move(block_fields);
        }
        graph_field.value = std::move(groups);
        output.value = std::move(fields);
        return true;
    }
}
