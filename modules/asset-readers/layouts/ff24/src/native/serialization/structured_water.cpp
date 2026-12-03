#include "structured_water.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用唯一SourceState读取水体资产及其原生私有数组，不解释未知数值语义。 */
        class WaterReader {
        public:
            explicit WaterReader(SourceState &source) : source(source) {}

            /** @brief 03b16670：216B头的136B内嵌描述后读取独立64B私有描述。 */
            bool system(std::uint64_t header, diagnostics::Failure &failure) {
                return source.read_asset(header + 8, 11, failure) && source.read_asset(header + 16, 21, failure) &&
                    arrays136(header + 24, failure) &&
                    source.read_fields(
                        header + 160, 1, 64, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return source.read_asset(data + 32, 9, failure) && stream_array(data, 40, 24, 16, 3, failure) &&
                        stream_array(data, 48, 28, 2, 3, failure);
                }, failure);
            }

            /** @brief 03b15d10：16B组及32B行两层都按普通/shared/private指针读取。 */
            bool buoyancy(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           1296,
                           1288,
                           16,
                           7,
                           false,
                           [&](std::uint64_t group, diagnostics::Failure &failure) {
                    return fields(group, 8, 4, 32, 7, false, [&](std::uint64_t row, diagnostics::Failure &failure) {
                        return effect_row(row, failure);
                    }, failure);
                },
                           failure) &&
                    fields(header,
                        1312,
                        1304,
                        32,
                        7,
                        false,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_row(row, failure);
                },
                        failure) &&
                    fields(header, 1328, 1320, 32, 7, false, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_row(row, failure);
                }, failure);
            }

            bool visibility(std::uint64_t header, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 7; ++index) {
                    if (!source.read_asset(header + 384 + index * 8, 21, failure)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < 3; ++index) {
                    if (!source.read_asset(header + 440 + index * 8, 62, failure)) {
                        return false;
                    }
                }
                return true;
            }

        private:
            bool array(std::uint64_t slot,
                std::size_t count,
                std::size_t bytes,
                std::size_t mask,
                diagnostics::Failure &failure) {
                std::optional<std::uint64_t> output;
                return source.read_array(slot, count, bytes, mask, true, output, failure);
            }

            bool counted(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.value(header + count_offset, 4, count, failure) &&
                    array(header + pointer_offset, count, bytes, mask, failure);
            }

            template<typename Reader>
            bool fields(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                Reader &&read_row,
                diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header + count_offset, 4, count, failure)) {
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

            bool image_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.value(header + count_offset, 4, count, failure) &&
                    source.read_image_array(header + pointer_offset, count, failure);
            }

            bool stream_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                diagnostics::Failure &failure) {
                return source.push_stream(3, failure) &&
                    counted(header, pointer_offset, count_offset, bytes, mask, failure) && source.pop_stream(failure);
            }

            /** @brief 03aeccb0：64B行、图像数组和两个stream3原始区，乘积按u32回绕。 */
            bool arrays136(std::uint64_t header, diagnostics::Failure &failure) {
                if (!fields(header,
                        72,
                        44,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 40, 28, 2, 1, failure) && counted(row, 48, 28, 8, 7, failure) &&
                        image_array(row, 56, 32, failure);
                },
                        failure) ||
                    !counted(header, 80, 48, 48, 3, failure) || !image_array(header, 88, 52, failure) ||
                    !image_array(header, 96, 56, failure) || !stream_array(header, 104, 48, 148, 15, failure) ||
                    !source.push_stream(3, failure)) {
                    return false;
                }
                std::uint64_t width;
                std::uint64_t height;
                if (!source.value(header + 64, 4, height, failure) || !source.value(header + 60, 4, width, failure) ||
                    !array(header + 120, static_cast<std::uint32_t>(width * height), 4, 3, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                source.describe_field(header + 60, "grid_width");
                source.describe_field(header + 64, "grid_height");
                source.describe_field(header + 120, "grid_record_indices", "grid_width * grid_height");
                source.describe_field(header + 48, "grid_tile_count");
                source.describe_field(header + 80, "grid_tile_records", "grid_tile_count");
                source.describe_field(header + 104, "grid_tile_shader_records", "grid_tile_count");
                return true;
            }

            bool effect_row(std::uint64_t row, diagnostics::Failure &failure) {
                return source.read_string(row + 8, failure) && source.read_asset(row + 16, 62, failure);
            }

            SourceState &source;
        };
    }

    bool read_water_system(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        WaterReader reader(source);
        return reader.system(header, failure);
    }
    bool read_water_buoyancy(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        WaterReader reader(source);
        return reader.buoyancy(header, failure);
    }
    bool read_water_visibility(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        WaterReader reader(source);
        return reader.visibility(header, failure);
    }
}
