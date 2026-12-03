#pragma once

#include "structured_data.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <limits>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 调试缓冲的原生计数、槽位和元素宽度。
     * @note 字段名及标量类型来自 IW8 PhysicsDebugData 声明与本格式加载布局的逐项对应。
     * FF24 03AFF850、FF25 MP 01F05160 / SP 01EDA890 分别核验记录重排与 12/2/4 B 载荷。
     * 声明来源固定于 OpenIW8 6c01a9548e4d5f7e1185369a62846f2c6f8304ba 的
     * archive_impl_physicsdebugdata_db.h；运行时用途和实例覆盖与静态解析分别记录。
     */
    struct PhysicsDebugBuffer {
        const char *name;
        std::size_t count_offset, slot, stride;
    };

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
    inline asset::DataField physics_debug_bounds(
        const char *name, std::span<const std::uint8_t> root, std::size_t offset) {
        const auto bytes = root.subspan(offset, 24);
        asset::DataValue::Object fields;
        constexpr std::array names{"midPoint", "halfSize"};
        constexpr SourceWord components[] = {{"x", 0, 4, "f32 LE"}, {"y", 4, 4, "f32 LE"}, {"z", 8, 4, "f32 LE"}};
        for (std::size_t index = 0; index < names.size(); ++index) {
            const auto vector = bytes.subspan(index * 12, 12);
            fields.push_back(
                {names[index], with_encoding({source_words(vector, components)}, index * 12, "vec3 f32 LE", vector)});
        }
        return {name, with_encoding({std::move(fields)}, offset, "Bounds", bytes)};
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
                const bool vector = buffer.stride == 12;
                table->columns = vector
                    ? std::vector<asset::DataColumn>{{"Index", {}, {}}, {"x", {}, {}}, {"y", {}, {}}, {"z", {}, {}}}
                    : std::vector<asset::DataColumn>{{"Index", {}, {}}, {"Value", {}, {}}};
                for (auto &column : table->columns) {
                    column.values.reserve(count);
                }
                const auto payload = std::span<const std::uint8_t>(original);
                const auto width = vector ? 4 : buffer.stride;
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
     * @note FF24 根 312 B，内嵌块 128 B，行 48 B；FF25 根 136 B，行重排为 40 B。
     * 首字始终保留本格式的 64 位注册键，不采用旧版 XString。所有指针均为源内 presence 槽。
     */
    template<class Access, class Position>
    bool physics_debug_data(const Access &reader,
        Position header,
        std::span<const std::uint8_t> root,
        bool ff24,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using asset::DataValue;
        if (root.size() != (ff24 ? 312 : 136)) {
            failure = {"invalid_content", "Physics debug data root has an invalid size"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        constexpr auto alignment_gap = [](std::size_t offset) {
            return SourceWord{.name = {}, .offset = offset, .width = 4, .format = {}, .alignment_padding = true};
        };
        constexpr SourceWord key[] = {{"registered_asset_key", 0, 8, "u64 LE", true}};
        constexpr SourceWord statistics[] = {{"numVertsTotal", 0x00, 4, "i32 LE"},
            {"numTrisTotal", 0x04, 4, "i32 LE"},
            {"numVertsGeneral", 0x08, 4, "i32 LE"},
            {"numTrisGeneral", 0x0c, 4, "i32 LE"},
            {"numVertsCharacter", 0x10, 4, "i32 LE"},
            {"numTrisCharacter", 0x14, 4, "i32 LE"},
            {"numVertsItem", 0x18, 4, "i32 LE"},
            {"numTrisItem", 0x1c, 4, "i32 LE"},
            {"numVertsWeapon", 0x20, 4, "i32 LE"},
            {"numTrisWeapon", 0x24, 4, "i32 LE"},
            {"numVertsMisc", 0x28, 4, "i32 LE"},
            {"numTrisMisc", 0x2c, 4, "i32 LE"}};
        constexpr SourceWord ff24_row[] = {{"numVerts", 0x00, 4, "u32 LE"},
            alignment_gap(0x04),
            {"vertices", 0x08, 8, "presence token"},
            {"numIndices", 0x10, 4, "u32 LE"},
            alignment_gap(0x14),
            {"indices", 0x18, 8, "presence token"},
            {"numAreas", 0x20, 4, "u32 LE"},
            alignment_gap(0x24),
            {"areas", 0x28, 8, "presence token"}};
        constexpr SourceWord ff25_row[] = {{"vertices", 0x00, 8, "presence token"},
            {"indices", 0x08, 8, "presence token"},
            {"numVerts", 0x10, 4, "u32 LE"},
            {"numIndices", 0x14, 4, "u32 LE"},
            {"numAreas", 0x18, 4, "u32 LE"},
            alignment_gap(0x1c),
            {"areas", 0x20, 8, "presence token"}};
        constexpr PhysicsDebugBuffer ff24_payloads[] = {
            {"vertices", 0x00, 0x08, 12}, {"indices", 0x10, 0x18, 2}, {"areas", 0x20, 0x28, 4}};
        constexpr PhysicsDebugBuffer ff25_payloads[] = {
            {"vertices", 0x10, 0x00, 12}, {"indices", 0x14, 0x08, 2}, {"areas", 0x18, 0x20, 4}};
        constexpr std::array groups_layout{
            std::pair{"numGeneralWorldMeshDebugDrawBuffers", "generalWorldMeshDebugDrawBuffers"},
            std::pair{"numCharacterWorldMeshDebugDrawBuffers", "characterWorldMeshDebugDrawBuffers"},
            std::pair{"numItemWorldMeshDebugDrawBuffers", "itemWorldMeshDebugDrawBuffers"},
            std::pair{"numWeaponWorldMeshDebugDrawBuffers", "weaponWorldMeshDebugDrawBuffers"},
            std::pair{"numMiscWorldMeshDebugDrawBuffers", "miscWorldMeshDebugDrawBuffers"}};
        const std::span<const SourceWord> fields_layout =
            ff24 ? std::span<const SourceWord>{ff24_row} : std::span<const SourceWord>{ff25_row};
        const auto payloads = ff24 ? std::span(ff24_payloads) : std::span(ff25_payloads);
        const std::size_t stride = ff24 ? 48 : 40;
        auto fields = source_words(root.first(8), key);
        const auto table_bytes = root.subspan(8, 128);
        const auto tables = reader.at(header, 8, table_bytes.size());
        auto groups = source_words(table_bytes.first(48), statistics);
        for (std::size_t index = 0; index < groups_layout.size(); ++index) {
            const auto offset = 0x30 + index * 16;
            const auto bytes = table_bytes.subspan(offset, 16);
            const auto word = bytes.subspan(8);
            const auto count = static_cast<std::size_t>(data_word(bytes.first(4)));
            std::optional<Position> records;
            if (!physics_debug_payload(reader, tables, offset + 8, word, count, stride, records, failure)) {
                return false;
            }
            DataValue rows;
            if (data_word(word)) {
                auto table = std::make_shared<asset::DataTable>();
                table->rows = count;
                table->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
                for (std::size_t row_index = 0; row_index < count; ++row_index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = reader.at(*records, row_index * stride, stride);
                    std::array<std::uint8_t, 48> original;
                    const auto row_bytes = std::span(original).first(stride);
                    if (!reader.original(row, row_bytes, failure)) {
                        return false;
                    }
                    auto row_fields = source_words(row_bytes, fields_layout);
                    if (!physics_debug_buffers(reader, row, row_bytes, payloads, row_fields, failure, stop)) {
                        return false;
                    }
                    table->columns[0].values.push_back({static_cast<std::uint64_t>(row_index)});
                    table->columns[1].values.push_back(with_encoding(
                        {std::move(row_fields)}, row_index * stride, "PhysicsWorldMeshDebugDrawBuffer", row_bytes));
                }
                rows =
                    physics_debug_target({std::shared_ptr<const asset::DataTable>(std::move(table))}, offset + 8, word);
            } else {
                rows = with_encoding({}, offset + 8, "presence token", word);
            }
            groups.push_back({groups_layout[index].first,
                with_encoding({static_cast<std::uint64_t>(count)}, offset, "u32 LE", bytes.first(4))});
            groups.push_back(source_alignment_padding(offset + 4, bytes.subspan(4, 4)));
            groups.push_back({groups_layout[index].second, std::move(rows)});
        }
        fields.push_back(
            {"worldMeshDebugData", with_encoding({std::move(groups)}, 8, "PhysicsWorldMeshDebugData", table_bytes)});
        if (ff24) {
            constexpr SourceWord pmove[] = {{"pmoveSamplesX", 0x00, 4, "i32 LE"},
                {"pmoveSamplesY", 0x04, 4, "i32 LE"},
                {"pmoveSampleSizeX", 0x08, 4, "f32 LE"},
                {"pmoveSampleSizeY", 0x0c, 4, "f32 LE"},
                {"pmoveNumTracesPerSample", 0x10, 4, "u32 LE"},
                {"pmoveTraceLength", 0x14, 4, "f32 LE"},
                {"pmoveNumSamples", 0x18, 4, "u32 LE"},
                alignment_gap(0x1c),
                {"pmoveSamplePositions", 0x20, 8, "presence token"},
                {"pmoveSampleHitCounts", 0x28, 8, "presence token"},
                {"pmoveSampleTimes", 0x30, 8, "presence token"},
                {"pmoveAverageTraceCost", 0x38, 4, "f32 LE"}};
            constexpr SourceWord bullet[] = {{"bulletSamplesX", 0x00, 4, "i32 LE"},
                {"bulletSamplesY", 0x04, 4, "i32 LE"},
                {"bulletSamplesZ", 0x08, 4, "i32 LE"},
                {"bulletSampleSizeX", 0x0c, 4, "f32 LE"},
                {"bulletSampleSizeY", 0x10, 4, "f32 LE"},
                {"bulletSampleSizeZ", 0x14, 4, "f32 LE"},
                {"bulletNumTracesPerSample", 0x18, 4, "u32 LE"},
                {"bulletNumSamples", 0x1c, 4, "u32 LE"},
                alignment_gap(0x20),
                {"bulletSamplePositions", 0x24, 8, "presence token"},
                {"bulletSampleHitCounts", 0x2c, 8, "presence token"},
                {"bulletSampleAverageTimes", 0x34, 8, "presence token"},
                {"bulletAverageTraceCost", 0x3c, 4, "f32 LE"},
                alignment_gap(0x40)};
            constexpr PhysicsDebugBuffer sample_buffers[] = {{"pmoveSamplePositions", 0xb8, 0xc0, 12},
                {"pmoveSampleHitCounts", 0xb8, 0xc8, 1},
                {"pmoveSampleTimes", 0xb8, 0xd0, 4},
                {"bulletSamplePositions", 0x110, 0x118, 12},
                {"bulletSampleHitCounts", 0x110, 0x120, 1},
                {"bulletSampleAverageTimes", 0x110, 0x128, 4}};
            fields.push_back(physics_debug_bounds("pmoveSampleBounds", root, 0x88));
            for (auto &field : source_words(root.subspan(0xa0, 0x3c), pmove, 0xa0)) {
                fields.push_back(std::move(field));
            }
            fields.push_back(physics_debug_bounds("bulletSampleBounds", root, 0xdc));
            for (auto &field : source_words(root.subspan(0xf4, 0x44), bullet, 0xf4)) {
                fields.push_back(std::move(field));
            }
            if (!physics_debug_buffers(reader, header, root, sample_buffers, fields, failure, stop)) {
                return false;
            }
        }
        output.value = std::move(fields);
        return true;
    }
}
