#pragma once
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <algorithm>
#include <stop_token>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 检查本次表面集投影及实际子表中是否仍有非空的未解释字节；已识别填充不计入。 */
    inline bool surface_has_raw_fields(const asset::DataValue &value) {
        if (const auto *range = std::get_if<asset::DataRawRange>(&value.value)) {
            return range->length != 0 && !range->padding;
        }
        if (const auto *object = std::get_if<asset::DataValue::Object>(&value.value)) {
            return std::ranges::any_of(*object, [](const auto &field) {
                return surface_has_raw_fields(field.data);
            });
        }
        if (const auto *array = std::get_if<asset::DataValue::Array>(&value.value)) {
            return std::ranges::any_of(*array, surface_has_raw_fields);
        }
        if (const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&value.value); table && *table) {
            return std::ranges::any_of((*table)->columns, [](const auto &column) {
                return std::ranges::any_of(column.values, surface_has_raw_fields);
            });
        }
        return false;
    }

    /** @brief 各格式从自身细分记录解出的数量和引用位置，长度单位为字节。 */
    struct SurfaceTopologyLayout {
        std::size_t base_vertices, new_vertices, faces, quads, edges, vertices, fixed_vertices, normals;
        std::array<std::size_t, 4> slots, lengths;
    };

    /// @brief 读取单个细分数组，记录每行实际拥有的原生成员。
    inline bool surface_topology_array(std::span<const std::uint8_t> bytes,
        const SurfaceTopologyLayout &layout,
        std::size_t kind,
        std::size_t rows,
        std::optional<asset::DataPosition> source,
        asset::DataValue &output,
        diagnostics::Failure &failure) {
        using asset::DataValue;
        const auto length = bytes.size();
        const auto encode =
            [source](DataValue value, std::size_t at, std::string format, std::span<const std::uint8_t> raw) {
            auto position = source;
            if (position) {
                position->offset += at;
            }
            value.encoding = std::make_shared<asset::DataEncoding>(
                asset::DataEncoding{at, std::move(format), {raw.begin(), raw.end()}, position});
            return value;
        };
        const auto invalid = [&] {
            failure = {"invalid_content", "Surface subdivision table exceeds its declared source range"};
            return false;
        };
        const auto word = [](std::span<const std::uint8_t> bytes, std::size_t offset, std::size_t width) {
            return data_word(bytes.subspan(offset, width));
        };
        const auto numbers = [&](std::span<const std::uint8_t> bytes,
                                 std::size_t offset,
                                 std::size_t count,
                                 std::size_t width,
                                 std::size_t bound,
                                 DataValue &output) {
            if (offset > bytes.size() || count > (bytes.size() - offset) / width) {
                return false;
            }
            DataValue::Array values;
            values.reserve(count);
            for (std::size_t n = 0; n < count; ++n) {
                const auto at = offset + n * width;
                const auto raw = bytes.subspan(at, width);
                const auto value = data_word(raw);
                if (value >= bound) {
                    return false;
                }
                values.push_back(encode({value}, at, width == 2 ? "u16 LE" : "u32 LE", raw));
            }
            output.value = std::move(values);
            return true;
        };
        constexpr const char *columns[][6] = {{"word_offset", "vertex_count", "vertices"},
            {"endpoint_0", "endpoint_1", "word_2", "word_3"},
            {"header", "flags", "count", "source_vertex", "byte_offset", "adjacency"},
            {"descriptor", "pair_count", "byte_offset", "pairs"}};
        DataValue::Array elements;
        elements.reserve(rows);
        const auto pairs = [&](std::size_t offset, std::size_t count, std::size_t bound, DataValue &output) {
            if (!count) {
                output.value = DataValue::Array{};
                return true;
            }
            if (offset > length || count > (length - offset) / 4) {
                return false;
            }
            DataValue::Array values;
            for (std::size_t n = 0; n < count; ++n) {
                DataValue pair;
                if (!numbers(bytes, offset + n * 4, 2, 2, bound, pair)) {
                    return false;
                }
                values.push_back(std::move(pair));
            }
            output.value = std::move(values);
            return true;
        };
        for (std::size_t row = 0; row < rows; ++row) {
            asset::DataValue::Object members;
            const auto put =
                [&](std::size_t col, std::uint64_t value, std::size_t at, std::size_t width, const char *format) {
                members.push_back({columns[kind][col], encode({value}, at, format, bytes.subspan(at, width))});
            };
            if (kind == 0) {
                auto at = row * 8;
                auto count = std::uint64_t{4};
                auto width = std::size_t{2};
                if (row >= layout.quads) {
                    const auto offset = word(bytes, at, 4);
                    count = word(bytes, at + 4, 4);
                    put(0, offset, at, 4, "u32 LE; offset in u32 words");
                    put(1, count, at + 4, 4, "u32 LE");
                    if (offset > length / 4) {
                        return invalid();
                    }
                    at = offset * 4;
                    width = 4;
                }
                DataValue value;
                if (!numbers(bytes, at, count, width, layout.base_vertices, value)) {
                    return invalid();
                }
                members.push_back({"vertices", std::move(value)});
            } else if (kind == 1) {
                for (std::size_t col = 0; col < 4; ++col) {
                    const auto at = row * 8 + col * 2;
                    put(col, word(bytes, at, 2), at, 2, "u16 LE");
                }
            } else if (kind == 2) {
                const bool fixed = row < layout.fixed_vertices;
                const auto at = fixed ? row * 20 : layout.fixed_vertices * 20 + (row - layout.fixed_vertices) * 8;
                const auto extent = fixed ? 20u : 8u;
                if (at > length || extent > length - at) {
                    return invalid();
                }
                const auto header = word(bytes, at, 4);
                const auto flags = header & 255;
                const auto count = (header >> 8) & 255;
                put(0, header, at, 4, "u32 LE");
                put(1, flags, at, 1, "u8");
                put(2, count, at + 1, 1, "u8");
                put(3, header >> 16, at + 2, 2, "u16 LE");
                auto offset = at + 4;
                if (fixed) {
                    if (count > 4) {
                        return invalid();
                    }
                } else {
                    offset = word(bytes, at + 4, 4);
                    put(4, offset, at + 4, 4, "u32 LE");
                }
                auto active = fixed || !(flags & 3) ? count : 0;
                DataValue value;
                // 邻接对的第二词可以是 0xFFFF，保留两个原始 u16 的编码。
                if (!pairs(offset, active, 65536, value)) {
                    return invalid();
                }
                if (fixed && count < 4) {
                    DataValue::Array unused;
                    for (std::size_t slot = count; slot < 4; ++slot) {
                        const auto unused_offset = offset + slot * 4;
                        unused.push_back(encode(
                            {word(bytes, unused_offset, 4)}, unused_offset, "u32 LE", bytes.subspan(unused_offset, 4)));
                    }
                    const auto unused_at = offset + count * 4;
                    // 已知记录容量中的未用邻接槽按原值展示，不作为未解释范围或 ABI 对齐填充。
                    auto adjacency_fields = DataValue::Object{{"pairs", std::move(value)},
                        {"unused_slots",
                            encode(
                                {std::move(unused)}, unused_at, "u32 LE[]", bytes.subspan(unused_at, (4 - count) * 4)),
                            "ui.DataPreview.unused_adjacency_slots"}};
                    value.value = std::move(adjacency_fields);
                }
                members.push_back({"adjacency", std::move(value)});
            } else {
                const auto at = row * 4;
                const auto descriptor = word(bytes, at, 4);
                const auto count = descriptor >> 24;
                const auto offset = descriptor & 0xFFFFFF;
                put(0, descriptor, at, 4, "u32 LE");
                put(1, count, at + 3, 1, "u8");
                put(2, offset, at, 3, "u24 LE");
                DataValue value;
                if (!pairs(offset, count, layout.new_vertices, value)) {
                    return invalid();
                }
                members.push_back({"pairs", std::move(value)});
            }
            elements.push_back({std::move(members)});
        }
        output.value = std::move(elements);
        return true;
    }

    /// @brief 核验四个槽及范围。根视图保留读者，进入数组后才解释该范围内的偏移、标记及行。
    template<class Reader, class Location>
    bool surface_topology(const Reader &reader,
        Location owner,
        const SurfaceTopologyLayout &layout,
        asset::DataValue::Object &fields,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        constexpr std::array names = {"facePoints", "edgePoints", "vertexPoints", "normals"};
        if (layout.quads > layout.faces || layout.fixed_vertices > layout.vertices) {
            failure = {"invalid_content", "Invalid native surface subdivision selector counts"};
            return false;
        }
        const std::array row_counts{layout.faces, layout.edges, layout.vertices, layout.normals};
        constexpr std::array<std::size_t, 4> minimum_widths{8, 8, 8, 4};
        for (std::size_t kind = 0; kind < names.size(); ++kind) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto length = layout.lengths[kind];
            const auto rows = row_counts[kind];
            std::optional<Location> target;
            if (!reader.resolve(owner, layout.slots[kind], length, target, failure)) {
                return false;
            }
            auto &field = std::ranges::find(fields, std::string_view(names[kind]), &asset::DataField::name)->data;
            if (rows > length / minimum_widths[kind] || (!target && length)) {
                failure = {"invalid_content", "Surface subdivision table exceeds its declared source range"};
                return false;
            }
            if (!target) {
                field.value = std::monostate{};
                field.state = asset::DataFieldState::empty_reference;
                continue;
            }
            decltype(asset::DataEncoding::read_page) read;
            if (length && !reader.open_original(*target, length, read, failure)) {
                return false;
            }
            const auto position = reader.position(*target);
            if (position && length) {
                auto rule = std::make_shared<asset::DataReadRule>();
                rule->target = position;
                rule->target_size = length;
                field.read_rule = std::move(rule);
            }
            field.deferred_array =
                std::make_shared<const asset::DataValue::DeferredArray>(asset::DataValue::DeferredArray{rows,
                    [read = std::move(read), layout, kind, rows, length, position](
                        asset::DataValue &output, diagnostics::Failure &failure, std::stop_token stop) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::vector<std::uint8_t> bytes(length);
                return (!length || read(0, bytes, failure)) &&
                    surface_topology_array(bytes, layout, kind, rows, position, output, failure);
            }});
        }
        return true;
    }
}
