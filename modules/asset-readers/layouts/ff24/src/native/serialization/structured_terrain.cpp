#include "structured_terrain.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用唯一SourceState读取地形拥有的结构，未知数值按原字节保留。 */
        class TerrainReader {
        public:
            explicit TerrainReader(SourceState &source) : source(source) {}

            /** @brief 03b100f0：376B行、嵌入描述及原生共享图像/原始数组按声明顺序读取。 */
            bool terrain(std::uint64_t header, diagnostics::Failure &failure) {
                if (!fields(header,
                        16,
                        8,
                        4,
                        376,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return arrays376(row, failure);
                },
                        failure) ||
                    !counted(header, 32, 24, 4, 8, 3, true, failure) || !arrays32(header + 40, failure) ||
                    !fields(header,
                        80,
                        72,
                        4,
                        24,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return fields(row,
                               0,
                               16,
                               4,
                               40,
                               7,
                               true,
                               [&](std::uint64_t images, diagnostics::Failure &failure) {
                        return image_slots(images, 5, failure);
                    },
                               failure) &&
                        source.read_asset(row + 8, 21, failure);
                },
                        failure) ||
                    !counted(header, 96, 88, 4, 32, 3, true, failure) ||
                    !counted(header, 112, 104, 4, 8, 3, true, failure) ||
                    !counted(header, 120, 104, 4, 8, 3, true, failure) ||
                    !fields(header,
                        184,
                        180,
                        4,
                        8,
                        7,
                        false,
                        [&](std::uint64_t slot, diagnostics::Failure &failure) {
                    return source.read_asset(slot, 21, failure);
                },
                        failure) ||
                    !source.push_stream(3, failure) || !counted(header, 200, 192, 4, 8, 3, false, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                return fields(header,
                           224,
                           220,
                           4,
                           24,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return image_slots(row, 3, failure);
                },
                           failure) &&
                    counted(header, 240, 232, 4, 32, 3, true, failure) && arrays376(header + 312, failure) &&
                    counted(header, 712, 704, 4, 4, 1, true, failure) && source.read_asset(header + 728, 21, failure);
            }

            /** @brief 03b15540：24B行内的两个u32因子先回绕，再读取16B DataRef行。 */
            bool vhm(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           80,
                           76,
                           4,
                           24,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    std::uint64_t dimension;
                    return source.value(row + 4, 4, dimension, failure) &&
                        rows(row + 16,
                            static_cast<std::uint32_t>(dimension * dimension),
                            16,
                            7,
                            true,
                            [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return source.read_data_reference(data, failure);
                    },
                            failure);
                },
                           failure) &&
                    counted(header, 88, 68, 4, 2, 1, true, failure) && counted(header, 96, 68, 4, 2, 1, true, failure);
            }

            bool surface_maps(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           72,
                           68,
                           4,
                           16,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return image_slots(row, 2, failure);
                },
                           failure) &&
                    counted(header, 104, 96, 4, 2, 1, true, failure) &&
                    counted(header, 120, 112, 4, 4, 3, true, failure);
            }

            /** @brief 03ae2570：32B私有描述、两段16B对齐字节及各自独立的1B presence区。 */
            bool collision_tile(std::uint64_t header, diagnostics::Failure &failure) {
                return source.read_string(header + 40, failure) &&
                    rows(header + 48,
                        1,
                        32,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return fields(data, 8, 0, 4, 56, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                        return source.read_asset(row + 8, 3, failure) && source.read_asset(row + 16, 120, failure) &&
                            counted(row, 48, 44, 4, 16, 3, true, failure);
                    }, failure);
                },
                        failure) &&
                    counted(header, 80, 72, 4, 1, 15, true, failure) && array(header + 88, 1, 1, 0, true, failure) &&
                    counted(header, 104, 96, 4, 1, 15, true, failure) && array(header + 112, 1, 1, 0, true, failure);
            }

            bool volumetric_height_map(std::uint64_t header, diagnostics::Failure &failure) {
                return image_slots(header + 8, 3, failure);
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
            bool rows(std::uint64_t slot,
                std::size_t count,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                Reader &&read_row,
                diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, count, bytes, mask, presence, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.check_cancel(failure) || !read_row(data + index * bytes, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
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
                return source.value(header + count_offset, width, count, failure) &&
                    rows(header + pointer_offset, count, bytes, mask, presence, read_row, failure);
            }

            bool image_slots(std::uint64_t data, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.check_cancel(failure) || !source.read_asset(data + index * 8, 21, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03b0fb60：u16数量的48B行及u32数量的材质、22B原始行。 */
            bool arrays32(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           0,
                           28,
                           2,
                           48,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_data_reference(row, failure);
                },
                           failure) &&
                    fields(header,
                        8,
                        24,
                        4,
                        8,
                        7,
                        true,
                        [&](std::uint64_t slot, diagnostics::Failure &failure) {
                    return source.read_asset(slot, 11, failure);
                },
                        failure) &&
                    counted(header, 16, 24, 4, 22, 1, true, failure);
            }

            /** @brief 03b0fa40：高位长度描述和独立u64高32位数量对应普通/shared/private的u16数组。 */
            bool payload56(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t flags;
                if (!source.value(header + 32, 4, flags, failure)) {
                    return false;
                }
                if ((flags & 64) == 0 && !array(header + 8, flags >> 7, 16, 3, true, failure)) {
                    return false;
                }
                return source.read_streamed_payload(header + 16, header, failure) &&
                    counted(header, 48, 44, 4, 2, 1, false, failure);
            }

            /** @brief 03b10520：16B行内两个u32因子先回绕，原始行大小为36B。 */
            bool grid16(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 4, 16, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    std::uint64_t width;
                    std::uint64_t height;
                    return source.value(row, 4, width, failure) && source.value(row + 4, 4, height, failure) &&
                        array(row + 8, static_cast<std::uint32_t>(width * height), 36, 3, true, failure);
                }, failure);
            }

            /** @brief 03b0fc70：376B描述保留40B载荷、360B/112B共享行及各自逻辑流。 */
            bool arrays376(std::uint64_t header, diagnostics::Failure &failure) {
                if (!fields(header,
                        0,
                        8,
                        4,
                        40,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    std::uint64_t flags;
                    if (!source.value(row + 32, 4, flags, failure)) {
                        return false;
                    }
                    if ((flags & 64) == 0 && !array(row + 8, flags >> 7, 16, 3, true, failure)) {
                        return false;
                    }
                    return source.read_streamed_payload(row + 16, row, failure);
                },
                        failure) ||
                    !source.push_stream(3, failure) || !counted(header, 16, 12, 4, 2, 3, true, failure) ||
                    !source.pop_stream(failure) || !grid16(header + 32, failure) ||
                    !fields(header,
                        48,
                        56,
                        4,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_data_reference(row, failure);
                },
                        failure) ||
                    !fields(header,
                        200,
                        192,
                        4,
                        360,
                        7,
                        false,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row, 11, failure) && source.read_asset(row + 8, 11, failure) &&
                        array(row + 16, 1, 16, 1, false, failure) && array(row + 24, 1, 8, 1, false, failure);
                },
                        failure) ||
                    !fields(header, 248, 244, 4, 112, 7, false, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.push_stream(13, failure) && counted(row, 32, 28, 4, 120, 3, false, failure) &&
                        source.pop_stream(failure) && payload56(row + 48, failure);
                }, failure)) {
                    return false;
                }
                return counted(header, 264, 256, 4, 2, 1, false, failure) &&
                    source.read_asset(header + 272, 21, failure) && source.read_asset(header + 280, 21, failure);
            }

            SourceState &source;
        };
    }

    bool read_terrain(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        TerrainReader reader(source);
        return reader.terrain(header, failure);
    }

    bool read_vhm_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        TerrainReader reader(source);
        return reader.vhm(header, failure);
    }

    bool read_vtm_surface_maps(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        TerrainReader reader(source);
        return reader.surface_maps(header, failure);
    }

    bool read_collision_tile(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        TerrainReader reader(source);
        return reader.collision_tile(header, failure);
    }

    bool read_volumetric_height_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        TerrainReader reader(source);
        return reader.volumetric_height_map(header, failure);
    }
}
