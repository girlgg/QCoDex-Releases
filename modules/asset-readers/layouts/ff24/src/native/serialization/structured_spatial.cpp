#include "structured_spatial.hpp"
#include "structured_world_entities.hpp"
#include "structured_world_geometry.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用SourceState读取空间组织的私有数据；资产正文仍经唯一typed入口定位。 */
        class SpatialReader {
        public:
            explicit SpatialReader(SourceState &source) : source(source) {}

            /** @brief 03b113c0：根+8的三个48B描述已在固定头内，私有192B区仅按presence存在。 */
            bool streaming_info(std::uint64_t header, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 3; ++index) {
                    if (!streaming_assets48(header + 8 + index * 48, failure)) {
                        return false;
                    }
                }
                return source.read_fields(
                    header + 152, 1, 192, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return streaming_names192(data, failure);
                }, failure);
            }

            bool tree_override(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 16, 4, 16, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 8, 21, failure);
                }, failure);
            }

            bool dynamic_entity_list(std::uint64_t header, diagnostics::Failure &failure) {
                if (!dynamic_rows(header, 24, 12, failure) || !dynamic_rows(header, 32, 16, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 2; ++index) {
                    if (!source.read_fields(header + 40 + index * 8,
                            1,
                            56,
                            7,
                            false,
                            [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return counted(data, 0, 48, 4, 4, 3, false, failure) &&
                            counted(data, 8, 48, 4, 4, 3, false, failure) &&
                            counted(data, 16, 48, 4, 4, 3, false, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            }

            bool effect_map_zone(std::uint64_t header, diagnostics::Failure &failure) {
                return source.push_stream(11, failure) && array(header + 8, 1, 16, 7, true, failure) &&
                    source.pop_stream(failure) && read_world_effect_runtime_arrays(source, header + 24, failure);
            }

            bool edge_list(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 64, 56, 4, 32, 31, true, failure) &&
                    counted(header, 72, 56, 4, 8, 3, true, failure) &&
                    counted(header, 88, 80, 4, 368, 15, true, failure) &&
                    counted(header, 104, 96, 4, 128, 127, true, failure) &&
                    counted(header, 120, 112, 4, 4, 3, true, failure) &&
                    counted(header, 136, 128, 4, 4, 3, true, failure) &&
                    counted(header, 152, 144, 4, 12, 3, true, failure);
            }

            bool map_voxelized_state(std::uint64_t header, diagnostics::Failure &failure) {
                return array(header + 112, 1, 24, 3, false, failure);
            }

        private:
            bool array(std::uint64_t slot,
                std::size_t count,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                diagnostics::Failure &failure) {
                std::optional<std::uint64_t> output;
                return source.read_array(slot, count, bytes, mask, presence, output, failure);
            }

            bool counted(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t width,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.value(header + count_offset, width, count, failure) &&
                    array(header + pointer_offset, count, bytes, mask, presence, failure);
            }

            template<typename Reader>
            bool fields(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t width,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                Reader &&read_row,
                diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header + count_offset, width, count, failure)) {
                    return false;
                }
                return source.read_fields(header + pointer_offset,
                    count,
                    bytes,
                    mask,
                    presence,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.check_cancel(failure) || !read_row(rows + index * bytes, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                    failure);
            }

            bool typed_array(std::uint64_t slot, std::size_t count, std::uint32_t kind, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, count, 8, 7, true, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_asset(pointers + index * 8, kind, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool dynamic_rows(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                diagnostics::Failure &failure) {
                return fields(header,
                    pointer_offset,
                    count_offset,
                    4,
                    88,
                    7,
                    true,
                    [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row, 9, failure) && array(row + 8, 1, 28, 3, false, failure);
                },
                    failure);
            }

            /** @brief 03adc670：48B描述含图像、8类资产及由每个16B行+12给出的原生资产类型。 */
            bool streaming_assets48(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                std::uint64_t extra;
                if (!source.value(header + 32, 4, count, failure) || !source.value(header + 44, 4, extra, failure) ||
                    !typed_array(header, static_cast<std::uint32_t>(count + extra), 21, failure) ||
                    !array(header + 8, static_cast<std::uint32_t>(count * 8u + 31u) >> 5, 4, 3, true, failure) ||
                    !source.value(header + 36, 4, count, failure) || !typed_array(header + 16, count, 8, failure)) {
                    return false;
                }
                return fields(header, 24, 40, 4, 16, 7, true, [&](std::uint64_t group, diagnostics::Failure &failure) {
                    std::uint64_t kind;
                    return source.value(group + 12, 4, kind, failure) &&
                        fields(group, 0, 8, 4, 8, 7, true, [&](std::uint64_t slot, diagnostics::Failure &failure) {
                        return source.read_asset(slot, static_cast<std::uint32_t>(kind), failure);
                    }, failure);
                }, failure);
            }

            /** @brief 03b11210：三个内嵌16B组的二级u16数组由同组第一指针逐项选择数量。 */
            bool streaming_ranges80(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 48, 72, 4, 4, 3, true, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header + 76, 4, count, failure)) {
                    return false;
                }
                for (std::size_t group_index = 0; group_index < 3; ++group_index) {
                    const auto group = header + group_index * 16;
                    if (!array(group, count, 2, 1, false, failure) ||
                        !source.read_fields(
                            group + 8, count, 8, 7, false, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            const auto slot = pointers + index * 8;
                            std::uint64_t encoded;
                            std::uint64_t counts;
                            std::uint64_t count_at;
                            std::uint64_t selected;
                            if (!source.check_cancel(failure) || !source.value(slot, 8, encoded, failure)) {
                                return false;
                            }
                            if (encoded != shared_inline && encoded != private_inline) {
                                if (!array(slot, 0, 2, 1, false, failure)) {
                                    return false;
                                }
                                continue;
                            }
                            if (!source.value(group, 8, counts, failure) ||
                                !checked_add(counts, index * 2, count_at, failure) ||
                                !source.value(count_at, 2, selected, failure) ||
                                !array(slot, selected, 2, 1, false, failure)) {
                                return false;
                            }
                        }
                        return true;
                    }, failure)) {
                        return false;
                    }
                }
                return array(header + 56, count, 2, 1, true, failure) && array(header + 64, count, 2, 1, true, failure);
            }

            bool named_rows(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                diagnostics::Failure &failure) {
                return fields(header,
                    pointer_offset,
                    count_offset,
                    4,
                    bytes,
                    7,
                    true,
                    [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_string(row, failure);
                },
                    failure);
            }

            /** @brief 03b13c90：192B私有头的真实CString槽与64B行原始区，原始名称不归类语言。 */
            bool streaming_names192(std::uint64_t header, diagnostics::Failure &failure) {
                return named_rows(header, 8, 0, 8, failure) && counted(header, 16, 0, 4, 4, 3, true, failure) &&
                    streaming_ranges80(header + 24, failure) && named_rows(header, 104, 164, 16, failure) &&
                    named_rows(header, 112, 168, 24, failure) && named_rows(header, 120, 172, 16, failure) &&
                    fields(header,
                        128,
                        176,
                        4,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 24, 57, 1, 8, 3, true, failure);
                },
                        failure) &&
                    source.read_fields(header + 136,
                        1,
                        24,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return read_world_dual_data(source, data, failure);
                },
                        failure) &&
                    counted(header, 144, 152, 4, 4, 3, true, failure);
            }

            SourceState &source;
        };
    }

    bool read_streaming_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.streaming_info(header, failure);
    }
    bool read_stream_tree_override(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.tree_override(header, failure);
    }
    bool read_dynamic_entity_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.dynamic_entity_list(header, failure);
    }
    bool read_effect_map_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.effect_map_zone(header, failure);
    }
    bool read_edge_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.edge_list(header, failure);
    }
    bool read_map_voxelized_state(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        SpatialReader reader(source);
        return reader.map_voxelized_state(header, failure);
    }
}
