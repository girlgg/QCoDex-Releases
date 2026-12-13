#pragma once

#include "physics_debug_layout.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 解析非空的本地载荷槽并核验完整字节范围。
    template<class Access, class Position>
    bool physics_debug_payload(const Access &reader,
        Position base,
        std::size_t slot,
        std::span<const std::uint8_t> wire,
        std::size_t count,
        std::size_t stride,
        std::optional<Position> &target,
        diagnostics::Failure &failure) {
        if (!data_word(wire)) {
            return true;
        }
        if (count > (std::numeric_limits<std::size_t>::max)() / stride) {
            failure = {"invalid_content", "Physics debug data array exceeds its source range"};
            return false;
        }
        if (!count) {
            return true;
        }
        if (!reader.resolve(base, slot, count * stride, target, failure)) {
            return false;
        }
        if (!target) {
            failure = {"invalid_content", "Physics debug data array has no materialized source"};
            return false;
        }
        return true;
    }

    /// @brief 非空 presence 槽保留原始 token，点击时进入已解析的本地数组。
    inline asset::DataValue physics_debug_target(
        asset::DataValue elements, std::size_t offset, std::span<const std::uint8_t> wire) {
        auto value = with_encoding(
            {asset::DataValue::Object{{"Elements", std::move(elements)}}}, offset, "presence token", wire);
        value.summary = asset::DataSymbol{data_word(wire), {}};
        value.navigation_field = 0;
        return value;
    }

    /// @brief 按声明把 24 B Bounds 展开为中心与半尺寸，每个向量保留三个 f32 分量。
    inline asset::DataValue physics_debug_bounds(
        std::span<const std::uint8_t> root, std::size_t offset, const RecordLayout &layout) {
        const auto bytes = root.subspan(offset, layout.size);
        auto fields = source_words(bytes, layout.words);
        constexpr SourceWord components[] = {{"x", 0, 4, "f32 LE"}, {"y", 4, 4, "f32 LE"}, {"z", 8, 4, "f32 LE"}};
        for (const auto name : {"midPoint", "halfSize"}) {
            const auto at = layout.at(name);
            const auto vector = bytes.subspan(at, 12);
            const auto field = std::ranges::find(fields, name, &asset::DataField::name);
            field->data = with_encoding({source_words(vector, components)}, at, "vec3 f32 LE", vector);
        }
        return with_encoding({std::move(fields)}, offset, "Bounds", bytes);
    }

    /** @brief 逐元素展开 vec3、u16 索引、f32 面积／耗时和原始命中字节。
     * @note 1 B 声明为 char，按 u8 保留完整位模式，不推断尚未证实的命中计数算法。
     * 非零槽且数量为零时显示空表，不消费载荷。非零数量始终核验完整绑定和原始范围。
     */
    template<class Access, class Position>
    bool physics_debug_buffers(const Access &reader,
        Position base,
        std::span<const std::uint8_t> bytes,
        std::span<const PhysicsDebugBuffer> buffers,
        asset::DataValue::Object &fields,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        for (const auto &buffer : buffers) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto wire = bytes.subspan(buffer.slot, 8);
            const auto count = static_cast<std::size_t>(data_word(bytes.subspan(buffer.count_offset, 4)));
            std::optional<Position> target;
            if (!physics_debug_payload(reader, base, buffer.slot, wire, count, buffer.stride, target, failure)) {
                return false;
            }
            asset::DataValue value;
            if (data_word(wire)) {
                std::vector<std::uint8_t> original(count * buffer.stride);
                if (target && !reader.original(*target, original, failure)) {
                    return false;
                }
                auto table = std::make_shared<asset::DataTable>();
                table->rows = count;
                using Element = PhysicsDebugBuffer::Element;
                const bool vector = buffer.element == Element::vec3;
                table->columns = vector
                    ? std::vector<asset::DataColumn>{{"Index", {}, {}}, {"x", {}, {}}, {"y", {}, {}}, {"z", {}, {}}}
                    : std::vector<asset::DataColumn>{{"Index", {}, {}}, {"Value", {}, {}}};
                for (auto &column : table->columns) {
                    column.values.reserve(count);
                }
                const auto payload = std::span<const std::uint8_t>(original);
                const auto width = buffer.element == Element::u8 ? 1u : buffer.element == Element::u16 ? 2u : 4u;
                const auto format = width == 1 ? "u8" : width == 2 ? "u16 LE" : "f32 LE";
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    table->columns[0].values.push_back({static_cast<std::uint64_t>(index)});
                    for (std::size_t component = 0; component < table->columns.size() - 1; ++component) {
                        const auto offset = index * buffer.stride + component * width;
                        const auto raw = payload.subspan(offset, width);
                        const auto bits = data_word(raw);
                        asset::DataValue element = width < 4
                            ? asset::DataValue{bits}
                            : asset::DataValue{double(std::bit_cast<float>(static_cast<std::uint32_t>(bits)))};
                        table->columns[component + 1].values.push_back(
                            with_encoding(std::move(element), offset, format, raw));
                    }
                }
                asset::DataValue elements{std::shared_ptr<const asset::DataTable>(std::move(table))};
                elements.encoding = std::make_shared<const asset::DataEncoding>(
                    asset::DataEncoding{0, vector ? "vec3 f32 LE[]" : std::string(format) + "[]", std::move(original)});
                value = physics_debug_target(std::move(elements), buffer.slot, wire);
            } else {
                value = with_encoding({}, buffer.slot, "presence token", wire);
            }
            const auto field = std::ranges::find(fields, buffer.name, &asset::DataField::name);
            field->data = std::move(value);
        }
        return true;
    }

    /** @brief 解出物理调试根、世界网格统计、五类绘制缓冲和 FF24 采样数据，保留全部原始编码。
     * @note 当前来源的结构和读入成功的绑定共同决定可展开范围。
     */
    template<class Access, class Position>
    bool physics_debug_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> root,
        const PhysicsDebugLayouts &layouts,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using asset::DataValue;
        if (root.size() != layouts.root.size) {
            failure = {"invalid_content", "Physics debug data root has an invalid size"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto fields = source_words(root, layouts.root.words);
        const auto offset = layouts.root.at(physics_debug_mesh_field);
        const auto table_bytes = root.subspan(offset, layouts.mesh.size);
        const auto tables = reader.at(header, offset, table_bytes.size());
        auto groups = source_words(table_bytes, layouts.mesh.words);
        for (const auto step : layouts.mesh.read_order) {
            const auto name = physics_debug_groups[step];
            const auto slot = layouts.mesh.at(name);
            const auto stride = layouts.row.size;
            const auto word = table_bytes.subspan(slot, 8);
            const auto count = static_cast<std::size_t>(data_word(table_bytes.subspan(layouts.mesh.count_at(name), 4)));
            std::optional<Position> records;
            if (!physics_debug_payload(reader, tables, slot, word, count, stride, records, failure)) {
                return false;
            }
            DataValue rows;
            if (data_word(word)) {
                auto table = std::make_shared<asset::DataTable>();
                table->rows = count;
                table->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
                std::vector<std::uint8_t> original(stride);
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = reader.at(*records, index * stride, stride);
                    if (!reader.original(row, original, failure)) {
                        return false;
                    }
                    auto values = source_words(original, layouts.row.words);
                    if (!physics_debug_buffers(reader, row, original, layouts.row_buffers, values, failure, stop)) {
                        return false;
                    }
                    table->columns[0].values.push_back({static_cast<std::uint64_t>(index)});
                    table->columns[1].values.push_back(with_encoding(
                        {std::move(values)}, index * stride, "PhysicsWorldMeshDebugDrawBuffer", original));
                }
                rows = physics_debug_target({std::shared_ptr<const asset::DataTable>(std::move(table))}, slot, word);
            } else {
                rows = with_encoding({}, slot, "presence token", word);
            }
            const auto group = std::ranges::find(groups, name, &asset::DataField::name);
            group->data = std::move(rows);
        }
        const auto mesh = std::ranges::find(fields, physics_debug_mesh_field, &asset::DataField::name);
        mesh->data = with_encoding({std::move(groups)}, offset, "PhysicsWorldMeshDebugData", table_bytes);
        if (layouts.has_samples) {
            for (const auto name : {"pmoveSampleBounds", "bulletSampleBounds"}) {
                const auto field = std::ranges::find(fields, name, &asset::DataField::name);
                field->data = physics_debug_bounds(root, layouts.root.at(name), layouts.bounds);
            }
            if (!physics_debug_buffers(reader, header, root, layouts.sample_buffers, fields, failure, stop)) {
                return false;
            }
        }
        output.value = std::move(fields);
        return true;
    }
}
