#include "structured_world_geometry.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用SourceState读取地图几何私有结构；不另建流、引用或字段上下文。 */
        class GeometryReader {
        public:
            explicit GeometryReader(SourceState &source) : source(source) {}

            bool collision_fields(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header, 4, count, failure) ||
                    !source.read_fields(
                        header + 8, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_asset(rows + index * 32 + 16, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
                return counted(header, 24, 16, 4, 32, 3, false, failure) &&
                    counted(header, 40, 32, 4, 20, 3, false, failure) &&
                    counted(header, 56, 48, 4, 20, 3, false, failure) &&
                    counted(header, 72, 64, 4, 12, 3, false, failure) &&
                    counted(header, 80, 0, 4, 2, 0, false, failure);
            }

            bool dual_data(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 0, 16, 4, 1, 0, false, failure) &&
                    counted(header, 8, 20, 4, 4, 3, false, failure);
            }

            bool collision_map(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.read_asset(header + 16, 47, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header + 32, 1, count, failure) ||
                    !source.read_fields(header + 24,
                        count,
                        104,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 104;
                        std::uint64_t inner_count;
                        if (!source.value(row + 52, 2, inner_count, failure) ||
                            !source.read_fields(row + 80,
                                inner_count,
                                16,
                                7,
                                true,
                                [&](std::uint64_t inner, diagnostics::Failure &failure) {
                            for (std::size_t item = 0; item < inner_count; ++item) {
                                if (!counted(inner + item * 16, 8, 0, 4, 16, 3, true, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure) ||
                            !source.read_asset(row + 72, 11, failure) || !source.read_asset(row + 96, 167, failure)) {
                            return false;
                        }
                        source.describe_field(row + 72, "material");
                        source.describe_field(row + 96, "time_lapse_sky");
                    }
                    return true;
                },
                        failure) ||
                    !collision_fields(header + 40, failure) || !counted(header, 200, 196, 4, 1, 15, true, failure) ||
                    !counted(header, 8664, 8656, 4, 16, 7, true, failure) ||
                    !array(header + 8680, 1, 8216, 3, false, failure)) {
                    return false;
                }
                source.describe_field(header + 24, "collision_objects", "collision_object_count");
                source.describe_field(header + 32, "collision_object_count");
                std::uint64_t extra_count;
                return source.value(header + 8688, 4, extra_count, failure) &&
                    source.read_fields(header + 8696,
                        extra_count,
                        32,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < extra_count; ++index) {
                        const auto row = rows + index * 32;
                        if (!counted(row, 16, 8, 4, 8, 7, true, failure) ||
                            !counted(row, 24, 8, 4, 4, 3, true, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) &&
                    source.read_string(header + 8704, failure);
            }

            bool common_map(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.read_data_reference(header + 48, failure) ||
                    !source.read_packed_data(header + 64, failure)) {
                    return false;
                }
                std::uint64_t light_count;
                if (!source.value(header + 108, 4, light_count, failure)) {
                    return false;
                }
                if (!source.read_fields(header + 112,
                        light_count,
                        200,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < light_count; ++index) {
                        if (!source.read_asset(rows + index * 200 + 192, 53, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !source.read_fields(header + 120,
                        light_count,
                        32,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < light_count; ++index) {
                        const auto row = rows + index * 32;
                        if (!counted(row, 8, 0, 1, 16, 3, true, failure) ||
                            !counted(row, 16, 1, 1, 1, 0, true, failure) ||
                            !counted(row, 24, 2, 1, 12, 3, true, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !light_arrays(header + 128, failure) ||
                    !source.read_fields(header + 240,
                        light_count,
                        200,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < light_count; ++index) {
                        if (!source.read_asset(rows + index * 200 + 192, 53, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !counted(header, 248, 108, 4, 2, 1, true, failure)) {
                    return false;
                }
                source.describe_field(header + 108, "light_record_count");
                source.describe_field(header + 112, "light_records_0", "light_record_count");
                source.describe_field(header + 240, "light_records_1", "light_record_count");
                source.describe_field(header + 248, "light_record_ids", "light_record_count");
                std::uint64_t bit_count;
                if (!source.value(header + 104, 4, bit_count, failure) ||
                    !array(header + 272, static_cast<std::uint32_t>(bit_count + 31) >> 5, 4, 3, true, failure) ||
                    !counted(header, 304, 296, 4, 2, 1, true, failure) || !source.read_string(header + 320, failure) ||
                    !source.read_string(header + 328, failure) || !counted(header, 344, 336, 4, 16, 3, true, failure) ||
                    !counted(header, 352, 336, 4, 2, 1, true, failure) ||
                    !counted(header, 368, 360, 4, 16, 3, true, failure) ||
                    !counted(header, 376, 360, 4, 2, 1, true, failure) || !key_arrays(header + 384, failure)) {
                    return false;
                }
                std::uint64_t string_count;
                return source.value(header + 416, 4, string_count, failure) &&
                    source.read_fields(
                        header + 424, string_count, 8, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < string_count; ++index) {
                        if (!source.check_cancel(failure) || !source.read_string(rows + index * 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool glass_map(std::uint64_t header, diagnostics::Failure &failure) {
                return source.read_fields(
                    header + 8, 1, 40, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    if (!counted(data, 0, 8, 4, 12, 3, true, failure)) {
                        return false;
                    }
                    std::uint64_t count;
                    return source.value(data + 16, 4, count, failure) &&
                        source.read_fields(data + 24,
                            count,
                            24,
                            7,
                            true,
                            [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            const auto row = rows + index * 24;
                            if (!source.check_cancel(failure) || !source.read_string(row, failure) ||
                                !counted(row, 16, 12, 2, 2, 1, true, failure)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure) &&
                        source.read_fields(
                            data + 32, 1, 24, 7, true, [&](std::uint64_t dual, diagnostics::Failure &failure) {
                        return dual_data(dual, failure);
                    }, failure);
                }, failure);
            }

            bool ai_paths(std::uint64_t header, diagnostics::Failure &failure) {
                for (const auto offset : {8u, 24u}) {
                    std::uint64_t count;
                    if (!source.value(header + offset, 4, count, failure) ||
                        !source.read_fields(header + offset + 8,
                            count,
                            200,
                            7,
                            true,
                            [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            // 03b26490只解释父200B行的96B前缀；脚本索引均在已读固定字节内。
                            if (!counted(rows + index * 200, 80, 88, 2, 16, 3, true, failure)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                }
                for (const auto offset : {64u, 80u}) {
                    std::size_t count;
                    if (!count_i32(header + offset, header + (offset == 64 ? 60 : 72), true, count, failure) ||
                        !source.read_fields(header + offset,
                            count,
                            24,
                            7,
                            true,
                            [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            if (!path_tree(rows + index * 24, 0, failure)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                }
                std::size_t count;
                return count_i32(header + 96, header + 88, true, count, failure) &&
                    source.read_fields(header + 96,
                        count,
                        24,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 24;
                        std::size_t child_count;
                        if (!count_i32(row + 16, row + 8, true, child_count, failure) ||
                            !source.read_fields(row + 16,
                                child_count,
                                24,
                                7,
                                true,
                                [&](std::uint64_t children, diagnostics::Failure &failure) {
                            for (std::size_t child = 0; child < child_count; ++child) {
                                if (!path_tree(children + child * 24, 0, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) &&
                    signed_array(header, 120, 112, 2, 1, failure) && signed_array(header, 160, 168, 4, 3, failure);
            }

            bool navigation_mesh(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t count;
                if (!count_i32(header + 24, header + 16, true, count, failure) ||
                    !source.read_fields(header + 24,
                        count,
                        112,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 112;
                        if (!signed_array(row, 96, 24, 1, 3, failure)) {
                            return false;
                        }
                        std::uint64_t present;
                        if (!source.value(row + 92, 1, present, failure)) {
                            return false;
                        }
                        std::size_t second_count = 0;
                        if (present && !count_i32(row + 104, row + 24, true, second_count, failure)) {
                            return false;
                        }
                        if (!array(row + 104, second_count, 1, 3, true, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !count_i32(header + 40, header + 32, true, count, failure) ||
                    !source.read_fields(header + 40,
                        count,
                        16,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 16;
                        std::size_t child_count;
                        if (!count_i32(row, row + 8, true, child_count, failure) ||
                            !source.read_fields(row,
                                child_count,
                                40,
                                7,
                                true,
                                [&](std::uint64_t children, diagnostics::Failure &failure) {
                            for (std::size_t child = 0; child < child_count; ++child) {
                                if (!signed_array(children + child * 40, 0, 8, 16, 3, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !count_i32(header + 56, header + 48, true, count, failure) ||
                    !source.read_fields(header + 56,
                        count,
                        32,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!signed_array(rows + index * 32, 0, 8, 16, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !count_i32(header + 72, header + 64, true, count, failure) ||
                    !source.read_fields(header + 72,
                        count,
                        56,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!signed_array(rows + index * 56, 0, 8, 16, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !signed_array(header, 88, 80, 72, 3, failure) || !signed_array(header, 104, 96, 12, 3, failure) ||
                    !signed_array(header, 120, 112, 36, 3, failure) ||
                    !count_i32(header + 136, header + 128, true, count, failure) ||
                    !source.read_fields(header + 136,
                        count,
                        16,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!signed_array(rows + index * 16, 0, 8, 36, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !signed_array(header, 176, 168, 56, 3, failure)) {
                    return false;
                }
                return source.read_fields(
                    header + 184, 1, 48, 7, true, [&](std::uint64_t section, diagnostics::Failure &failure) {
                    return navigation_section(section, failure);
                }, failure);
            }

            bool ai_region_graphs(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t count;
                if (!count_i32(header + 8, header + 16, true, count, failure) ||
                    !source.read_fields(header + 8,
                        count,
                        8,
                        7,
                        true,
                        [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!region_pointer(pointers + index * 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !count_i32(header + 24, header + 32, true, count, failure)) {
                    return false;
                }
                return source.read_fields(
                    header + 24, count, 48, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 48;
                        std::size_t child_count;
                        if (!count_i32(row + 32, row + 40, true, child_count, failure) ||
                            !source.read_fields(row + 32,
                                child_count,
                                552,
                                7,
                                true,
                                [&](std::uint64_t children, diagnostics::Failure &failure) {
                            for (std::size_t child = 0; child < child_count; ++child) {
                                const auto detail = children + child * 552;
                                if (!region_pointer(detail, failure) || !signed_array(detail, 8, 16, 16, 3, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool tactical_graph(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t count;
                return count_i32(header + 8, header + 16, true, count, failure) &&
                    source.read_fields(header + 8,
                        count,
                        208,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!tactical_record(rows + index * 208, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) &&
                    signed_array(header, 24, 32, 2, 1, failure) && signed_array(header, 40, 48, 4, 3, failure);
            }

            /** @brief 03aecef0：20440B根头之后按原生声明读取图形地图及1536个51类分区引用。 */
            bool graphics_map(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.read_string(header + 8, failure) || !graphics_indices(header + 88, failure) ||
                    !graphics_streams368(header + 192, failure) || !graphics_streams384(header + 560, failure) ||
                    !graphics_arrays80(header + 1000, failure) || !signed_array(header, 1096, 1084, 4, 3, failure) ||
                    !graphics_arrays496(header + 1104, failure) || !graphics_images(header + 1600, failure) ||
                    !signed_array(header, 2056, 2048, 64, 63, failure) || !graphics_arrays136(header + 2064, failure)) {
                    return false;
                }
                std::size_t count;
                if (!count_i32(header + 2208, header + 2200, true, count, failure) ||
                    !rows(header + 2208,
                        count,
                        72,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    if (!stream_fixed(row + 32, 64, 15, 14, true, failure) || !source.push_stream(14, failure) ||
                        !signed_array(row, 40, 24, 12, 3, failure) || !source.pop_stream(failure) ||
                        !source.push_stream(14, failure) || !signed_array(row, 48, 28, 16, 3, failure)) {
                        return false;
                    }
                    return source.pop_stream(failure);
                },
                        failure) ||
                    !count_i32(header + 2224, header + 2216, true, count, failure) ||
                    !rows(header + 2224,
                        count,
                        96,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 88, 21, failure);
                },
                        failure) ||
                    !count_i32(header + 2240, header + 2232, true, count, failure) ||
                    !rows(header + 2240,
                        count,
                        96,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 88, 21, failure);
                },
                        failure) ||
                    !graphics_arrays64(header + 4952, failure) || !graphics_arrays56(header + 5024, failure) ||
                    !graphics_volume40(header + 5080, failure) || !graphics_data104(header + 5120, failure) ||
                    !graphics_bindings96(header + 5224, failure) || !graphics_bindings96(header + 5320, failure) ||
                    !source.read_asset(header + 5424, 11, failure) || !source.read_asset(header + 5432, 21, failure) ||
                    !source.read_asset(header + 5440, 148, failure) ||
                    !graphics_arrays80_runtime(header + 5448, failure) ||
                    !source.read_asset(header + 5528, 21, failure) || !graphics_arrays40(header + 5560, failure) ||
                    !graphics_assets56(header + 5600, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 1536; ++index) {
                    if (!source.read_asset(header + 5664 + index * 8, 51, failure)) {
                        return false;
                    }
                }
                return graphics_indices16(header + 17952, failure) && source.read_asset(header + 17968, 135, failure) &&
                    graphics_images192(header + 18000, failure) &&
                    graphics_compressed_sun_shadow(header + 0x4710, failure) &&
                    graphics_arrays1792(header + 18304, failure) && graphics_sparse336(header + 20096, failure);
            }

            /** @brief 03aef120：376B分区根头，stream11固定区后再读取各私有描述与类型引用。 */
            bool graphics_zone(std::uint64_t header, diagnostics::Failure &failure) {
                return stream_fixed(header + 8, 16, 7, 11, true, failure) &&
                    graphics_zone_arrays48(header + 24, failure) &&
                    rows(header + 72,
                        1,
                        16,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return counted(data, 8, 0, 4, 2, 1, true, failure);
                },
                        failure) &&
                    rows(header + 80,
                        1,
                        3856,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_blobs(data, failure);
                },
                        failure) &&
                    graphics_zone_group48(header + 88, failure) &&
                    rows(header + 136,
                        1,
                        32,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_data32(data, failure);
                },
                        failure) &&
                    rows(header + 144,
                        1,
                        96,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_arrays96(data, failure);
                },
                        failure) &&
                    rows(header + 152,
                        1,
                        48,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_compressed_sun_shadow(data, failure);
                },
                        failure) &&
                    rows(header + 160,
                        1,
                        16,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return counted(data, 8, 0, 4, 152, 3, true, failure);
                },
                        failure) &&
                    rows(header + 168,
                        1,
                        72,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_grid72(data, failure);
                },
                        failure) &&
                    typed_rows(header, 184, 176, 194, failure) && source.read_asset(header + 232, 21, failure) &&
                    source.read_asset(header + 240, 21, failure) && graphics_zone_bindings80(header + 248, failure) &&
                    graphics_zone_arrays48_tail(header + 328, failure);
            }

        private:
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
            bool counted_rows(std::uint64_t header,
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

            bool stream_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                std::uint32_t stream,
                bool presence,
                diagnostics::Failure &failure) {
                return source.push_stream(stream, failure) &&
                    counted(header, pointer_offset, count_offset, 4, bytes, mask, presence, failure) &&
                    source.pop_stream(failure);
            }

            bool stream_fixed(std::uint64_t slot,
                std::size_t bytes,
                std::size_t mask,
                std::uint32_t stream,
                bool presence,
                diagnostics::Failure &failure) {
                return source.push_stream(stream, failure) && array(slot, 1, bytes, mask, presence, failure) &&
                    source.pop_stream(failure);
            }

            bool typed_rows(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::uint32_t kind,
                diagnostics::Failure &failure) {
                return counted_rows(header,
                    pointer_offset,
                    count_offset,
                    4,
                    8,
                    7,
                    true,
                    [&](std::uint64_t slot, diagnostics::Failure &failure) {
                    return source.read_asset(slot, kind, failure);
                },
                    failure);
            }

            bool stream_typed_rows(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::uint32_t kind,
                diagnostics::Failure &failure) {
                return source.push_stream(3, failure) &&
                    typed_rows(header, pointer_offset, count_offset, kind, failure) && source.pop_stream(failure);
            }

            /** @brief 03aed3b0：104B内嵌头的u32数量和原生数组对齐。 */
            bool graphics_indices(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 16, 0, 4, 68, 3, true, failure) &&
                    counted(header, 24, 4, 4, 4, 3, true, failure) && counted(header, 32, 8, 4, 2, 1, true, failure) &&
                    counted(header, 48, 40, 4, 2, 1, true, failure) &&
                    counted(header, 64, 56, 4, 2, 1, true, failure) &&
                    counted(header, 80, 72, 4, 2, 1, true, failure) && counted(header, 96, 88, 4, 2, 1, true, failure);
            }

            bool graphics_record16(std::uint64_t row, diagnostics::Failure &failure) {
                return source.read_asset(row, 9, failure);
            }

            /** @brief 03aea240：120B头的stream3数组各自保持对齐，原生计数均为u32。 */
            bool graphics_arrays120(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 4, 24, 3, true, failure) &&
                    counted(header, 24, 16, 4, 2, 1, true, failure) &&
                    stream_array(header, 40, 36, 32, 31, 3, true, failure) &&
                    stream_array(header, 56, 52, 32, 31, 3, true, failure) &&
                    stream_array(header, 72, 68, 2, 1, 3, true, failure) &&
                    stream_array(header, 88, 68, 4, 3, 3, true, failure) &&
                    stream_array(header, 104, 36, 4, 3, 3, true, failure);
            }

            /** @brief 03ae9ff0：数量加一、乘二均先在u32中回绕，再扩展成字节数。 */
            bool graphics_arrays168(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 8, 0, 4, 24, 3, true, failure) ||
                    !counted(header, 24, 16, 4, 2, 1, true, failure) ||
                    !counted(header, 40, 32, 4, 2, 1, true, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header + 32, 4, count, failure) ||
                    !array(header + 48, static_cast<std::uint32_t>(count + (count != 0)), 4, 3, true, failure) ||
                    !source.push_stream(3, failure) || !source.value(header + 56, 4, count, failure) ||
                    !array(header + 64, static_cast<std::uint32_t>(count * 2), 4, 3, true, failure) ||
                    !source.pop_stream(failure) || !stream_array(header, 80, 56, 4, 3, 3, true, failure) ||
                    !source.push_stream(3, failure) || !source.value(header + 92, 4, count, failure) ||
                    !array(header + 96, static_cast<std::uint32_t>(count * 2), 4, 3, true, failure) ||
                    !source.pop_stream(failure) || !counted(header, 112, 108, 4, 2, 1, true, failure) ||
                    !counted(header, 128, 108, 4, 4, 3, true, failure) || !source.value(header, 4, count, failure)) {
                    return false;
                }
                return array(header + 144, static_cast<std::uint32_t>(count * 2), 4, 3, true, failure);
            }

            /** @brief 03ae9df0：496B头内两个120B描述及一个168B描述不是独立资产。 */
            bool graphics_arrays496(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 4, 32, 3, true, failure) &&
                    counted(header, 24, 16, 4, 28, 3, true, failure) &&
                    counted(header, 40, 32, 4, 4, 3, true, failure) &&
                    counted(header, 56, 48, 4, 32, 3, true, failure) &&
                    counted(header, 72, 64, 4, 4, 1, true, failure) && graphics_arrays168(header + 80, failure) &&
                    graphics_arrays120(header + 248, failure) && graphics_arrays120(header + 368, failure);
            }

            /** @brief 03aeda10的64B描述以u64计算字节数，保留原生乘法的64位回绕。 */
            bool graphics_arrays64(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.value(header, 8, count, failure) && array(header + 8, count * 20, 1, 3, true, failure) &&
                    source.value(header + 16, 8, count, failure) &&
                    array(header + 24, count * 2, 1, 1, true, failure) &&
                    source.value(header + 32, 8, count, failure) &&
                    array(header + 40, count * 2, 1, 1, true, failure) &&
                    source.value(header + 48, 8, count, failure) && array(header + 56, count << 5, 1, 3, true, failure);
            }

            bool graphics_arrays56(std::uint64_t header, diagnostics::Failure &failure) {
                return stream_array(header, 16, 0, 2, 1, 3, true, failure) &&
                    stream_array(header, 24, 4, 4, 3, 3, true, failure) &&
                    stream_array(header, 32, 8, 20, 3, 3, true, failure) &&
                    stream_array(header, 48, 40, 4, 3, 3, true, failure);
            }

            /** @brief 03b10eb0：104B头及64B行共用SourceState的16B DataRef读取。 */
            bool graphics_data104(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted_rows(header,
                        0,
                        24,
                        4,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    std::uint64_t count_a;
                    std::uint64_t count_b;
                    return source.read_data_reference(row, failure) && source.value(row + 28, 2, count_a, failure) &&
                        source.value(row + 30, 2, count_b, failure) &&
                        array(row + 16, count_a + count_b, 8, 3, true, failure);
                },
                        failure) ||
                    !typed_rows(header, 8, 28, 11, failure) || !typed_rows(header, 16, 32, 21, failure) ||
                    !source.read_data_reference(header + 40, failure)) {
                    return false;
                }
                std::uint64_t count_a;
                std::uint64_t count_b;
                return source.value(header + 64, 2, count_a, failure) &&
                    source.value(header + 66, 2, count_b, failure) &&
                    array(header + 56, count_a + count_b, 8, 3, true, failure);
            }

            /** @brief 03af6690与03b254a0同构96B描述；资产数组分别为11、21、9类。 */
            bool graphics_bindings96(std::uint64_t header, diagnostics::Failure &failure) {
                return counted_rows(header,
                           0,
                           68,
                           4,
                           16,
                           7,
                           true,
                           [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return source.read_data_reference(data, failure);
                },
                           failure) &&
                    typed_rows(header, 8, 76, 11, failure) && typed_rows(header, 16, 80, 21, failure) &&
                    typed_rows(header, 24, 84, 9, failure) && counted(header, 32, 88, 4, 2, 1, true, failure);
            }

            bool graphics_arrays80_runtime(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 16, 4, 4, 3, true, failure) &&
                    counted(header, 24, 32, 4, 4, 3, true, failure) &&
                    stream_array(header, 40, 0, 32, 3, 3, true, failure) &&
                    stream_array(header, 48, 0, 40, 3, 3, true, failure) &&
                    stream_fixed(header + 64, 3072, 1, 4, true, failure);
            }

            bool graphics_arrays40(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 16, 0, 4, 20, 3, true, failure) &&
                    counted(header, 24, 4, 4, 16, 3, true, failure) && counted(header, 32, 8, 4, 128, 0, true, failure);
            }

            /** @brief 03aed640：56B头的两组资产与流4汇总区，汇总数量先按u32相加。 */
            bool graphics_assets56(std::uint64_t header, diagnostics::Failure &failure) {
                if (!stream_typed_rows(header, 16, 0, 11, failure) || !stream_typed_rows(header, 24, 4, 132, failure) ||
                    !stream_array(header, 32, 8, 8, 3, 3, true, failure) || !source.push_stream(4, failure)) {
                    return false;
                }
                std::uint64_t count_a;
                std::uint64_t count_b;
                return source.value(header, 4, count_a, failure) && source.value(header + 4, 4, count_b, failure) &&
                    array(header + 40, static_cast<std::uint32_t>(count_a + count_b), 4, 3, true, failure) &&
                    source.pop_stream(failure);
            }

            bool graphics_indices16(std::uint64_t header, diagnostics::Failure &failure) {
                return counted_rows(
                    header, 8, 4, 4, 24, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 8, 0, 2, 4, 1, true, failure);
                }, failure);
            }

            /** @brief 03aef6e0及尾调03ae9750：192B头包含72B描述，计数宽度分为u16与u32。 */
            bool graphics_images192(std::uint64_t header, diagnostics::Failure &failure) {
                for (const auto offset : {16, 24, 32, 56, 64, 72, 80}) {
                    if (!source.read_asset(header + offset, 21, failure)) {
                        return false;
                    }
                }
                if (!stream_array(header, 96, 88, 16, 3, 13, true, failure) ||
                    !stream_array(header, 104, 88, 60, 3, 13, true, failure) || !source.push_stream(13, failure) ||
                    !counted(header + 120, 32, 0, 2, 8, 3, true, failure) || !source.pop_stream(failure) ||
                    !source.push_stream(13, failure) || !counted(header + 120, 40, 2, 2, 4, 63, true, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                return stream_array(header + 120, 48, 4, 2, 1, 13, true, failure);
            }

            /** @brief 装载 036fbeb0 发布到 compressedSunShadow 的 World 内联头及原数组。 */
            bool graphics_compressed_sun_shadow(std::uint64_t header, diagnostics::Failure &failure) {
                return stream_array(header, 16, 0, 1, 0, 3, true, failure) &&
                    counted(header, 88, 4, 4, 4, 3, true, failure) && counted(header, 96, 8, 4, 4, 3, true, failure) &&
                    counted(header, 104, 12, 4, 12, 3, true, failure);
            }

            /** @brief 03aebb90：1792B头的十一项24B重复区保留128B原始单元及4B索引。 */
            bool graphics_arrays1792(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 1280, 1272, 4, 2, 1, true, failure) ||
                    !counted(header, 1296, 1288, 4, 80, 7, true, failure) ||
                    !counted(header, 1312, 1304, 4, 164, 3, true, failure) ||
                    !counted(header, 1328, 1320, 4, 442, 1, true, failure) ||
                    !counted(header, 1344, 1336, 4, 32, 7, true, failure) ||
                    !counted(header, 1360, 1352, 4, 27520, 3, true, failure) ||
                    !stream_array(header, 1376, 1368, 656, 3, 14, true, failure) ||
                    !counted(header, 1392, 1368, 4, 180, 3, true, failure) ||
                    !source.read_asset(header + 1400, 21, failure) || !source.read_asset(header + 1408, 21, failure) ||
                    !counted(header, 1424, 1416, 4, 32, 3, true, failure) ||
                    !counted(header, 1440, 1432, 4, 96, 3, true, failure) ||
                    !counted(header, 1456, 1448, 4, 44, 3, true, failure) ||
                    !counted(header, 1472, 1464, 4, 40, 3, true, failure) ||
                    !counted(header, 1488, 1480, 4, 128, 0, true, failure) ||
                    !counted(header, 1496, 1480, 4, 4, 3, true, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 11; ++index) {
                    const auto group = header + 1504 + index * 24;
                    if (!counted(group, 8, 0, 4, 128, 0, true, failure) ||
                        !counted(group, 16, 0, 4, 4, 3, true, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03aec590：96B头的六个u16计数区都属于stream11。 */
            bool graphics_runtime96(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.push_stream(11, failure) || !counted(header, 8, 0, 2, 4, 3, true, failure) ||
                    !source.pop_stream(failure) || !source.push_stream(11, failure) ||
                    !counted(header, 24, 16, 2, 2, 1, true, failure) || !source.pop_stream(failure) ||
                    !source.push_stream(11, failure) || !counted(header, 40, 32, 2, 2, 1, true, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                for (const auto offset : {48, 64, 80}) {
                    if (!source.push_stream(11, failure) || !counted(header + offset, 8, 0, 2, 4, 1, true, failure) ||
                        !source.pop_stream(failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03aec760：4280B头的264项16B描述逐项读取，不按总头大小跳过。 */
            bool graphics_indices4280(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 8, 0, 2, 4, 3, true, failure) || !counted(header, 16, 0, 2, 2, 1, true, failure) ||
                    !counted(header, 32, 24, 2, 24, 3, true, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 264; ++index) {
                    if (!source.check_cancel(failure) ||
                        !counted(header + 40 + index * 16, 8, 0, 2, 2, 1, true, failure)) {
                        return false;
                    }
                }
                return source.read_fields(
                    header + 4272, 1, 96, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_runtime96(data, failure);
                }, failure);
            }

            /** @brief 03aef530：40B内嵌头含03aeca30的194类指针数组及4280B私有头。 */
            bool graphics_volume40(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 4, 32, 3, true, failure) && typed_rows(header, 24, 16, 194, failure) &&
                    source.read_fields(
                        header + 32, 1, 4280, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_indices4280(data, failure);
                }, failure);
            }

            /** @brief 03aedef0：336B头的56B行与八个40B重复描述，保留u16行计数。 */
            bool graphics_sparse336(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted_rows(header, 0, 8, 4, 56, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 0, 48, 2, 12, 3, true, failure) &&
                        counted(row, 8, 52, 2, 6, 1, true, failure) && counted(row, 16, 50, 2, 2, 1, true, failure);
                }, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 8; ++index) {
                    const auto group = header + 16 + index * 40;
                    if (!counted(group, 0, 24, 4, 1, 0, true, failure) ||
                        !counted(group, 8, 28, 4, 4, 3, true, failure) ||
                        !counted(group, 16, 32, 4, 4, 3, true, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03aed7f0：四个stream7数组；头两项数量分别按4B、2B向上取整并保留u32回绕。 */
            bool graphics_zone_arrays48(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.push_stream(7, failure) && source.value(header, 4, count, failure) &&
                    array(header + 16, static_cast<std::uint32_t>(count + 3) & 0xfffffffcu, 1, 3, true, failure) &&
                    source.pop_stream(failure) && source.push_stream(7, failure) &&
                    source.value(header + 4, 4, count, failure) &&
                    array(header + 24, static_cast<std::uint32_t>(count + 1) & 0xfffffffeu, 2, 3, true, failure) &&
                    source.pop_stream(failure) && stream_array(header, 32, 8, 40, 3, 7, true, failure) &&
                    stream_array(header, 40, 12, 1, 3, 7, true, failure);
            }

            /** @brief 03aeb900：32乘3个40B描述在stream6中拥有mask255的原始字节。 */
            bool graphics_zone_blobs(std::uint64_t header, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 96; ++index) {
                    if (!source.check_cancel(failure) ||
                        !stream_array(header + 16 + index * 40, 32, 8, 1, 255, 6, true, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03ae9860：48B头的u16数量分别驱动两个流6数组，最后一项用u32字节数。 */
            /** @brief 装载 036fcfe0 发布到 compressedSunShadowStreamingData 的分区头及原数组。 */
            bool graphics_zone_compressed_sun_shadow(std::uint64_t header, diagnostics::Failure &failure) {
                return source.push_stream(6, failure) && counted(header, 8, 4, 2, 4, 3, true, failure) &&
                    source.pop_stream(failure) && source.push_stream(6, failure) &&
                    counted(header, 16, 4, 2, 4, 3, true, failure) && source.pop_stream(failure) &&
                    stream_array(header, 32, 24, 1, 0, 6, true, failure);
            }

            bool graphics_zone_arrays96(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 40, 36, 2, 4, 3, true, failure) &&
                    counted(header, 48, 38, 2, 4, 3, true, failure) &&
                    stream_array(header, 56, 0, 48, 3, 14, false, failure) &&
                    counted(header, 64, 0, 4, 4, 3, true, failure) && counted(header, 80, 6, 2, 24, 3, true, failure) &&
                    counted(header, 88, 0, 4, 16, 3, true, failure);
            }

            /** @brief 03aec2c0：32B头的DataRef行显式借用格式上下文{16,1,1}。 */
            bool graphics_zone_data32(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 2, 2, 1, true, failure) &&
                    counted(header, 16, 0, 2, 244, 3, true, failure) &&
                    counted_rows(header, 24, 4, 4, 32, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.push_field_context({16, 1, 1}, failure) && source.read_data_reference(row, failure) &&
                        source.pop_field_context(failure);
                }, failure);
            }

            /** @brief 03aebf60：三维乘积和第二项乘三先按u32运算，再扩展到字节长度。 */
            bool graphics_zone_grid72(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t x;
                std::uint64_t y;
                std::uint64_t z;
                if (!source.value(header + 12, 4, x, failure) || !source.value(header + 8, 4, y, failure) ||
                    !source.value(header + 4, 4, z, failure)) {
                    return false;
                }
                auto count = static_cast<std::uint32_t>(x * y);
                count = static_cast<std::uint32_t>(static_cast<std::uint64_t>(count) * z);
                if (!array(header + 32, count, 4, 3, true, failure) || !source.value(header + 24, 4, x, failure) ||
                    !source.value(header + 20, 4, y, failure) || !source.value(header + 16, 4, z, failure)) {
                    return false;
                }
                count = static_cast<std::uint32_t>(x * y);
                count = static_cast<std::uint32_t>(static_cast<std::uint64_t>(count) * z);
                count = static_cast<std::uint32_t>(count * 3u);
                return array(header + 40, count, 4, 3, true, failure) && source.read_asset(header + 48, 21, failure);
            }

            bool graphics_zone_bindings80(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count_a;
                std::uint64_t count_b;
                return counted(header, 24, 48, 4, 52, 3, true, failure) &&
                    counted(header, 32, 52, 4, 8, 3, true, failure) && source.value(header + 56, 4, count_a, failure) &&
                    source.value(header + 60, 4, count_b, failure) &&
                    array(header + 40, static_cast<std::uint32_t>(count_a + count_b), 24, 3, true, failure);
            }

            bool graphics_zone_arrays48_tail(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 0, 32, 4, 4, 1, true, failure) &&
                    counted(header, 8, 36, 4, 4, 1, true, failure) &&
                    counted(header, 16, 40, 4, 12, 3, true, failure) && counted(header, 24, 40, 4, 1, 0, true, failure);
            }

            /** @brief 03aea970：80B私有头全部数组在stream3，字段数量为u32。 */
            bool graphics_zone_arrays80(std::uint64_t header, diagnostics::Failure &failure) {
                return stream_array(header, 16, 0, 12, 3, 3, true, failure) &&
                    stream_array(header, 24, 4, 16, 31, 3, true, failure) &&
                    stream_array(header, 32, 4, 16, 31, 3, true, failure) &&
                    stream_array(header, 40, 8, 64, 31, 3, true, failure) &&
                    stream_array(header, 48, 12, 4, 31, 3, true, failure);
            }

            /** @brief 03aea720：232B头含有符号子数量与带高位长度标记的分离描述。 */
            bool graphics_zone_arrays232(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 24, 20, 4, 28, 3, true, failure) ||
                    !counted_rows(
                        header, 32, 20, 4, 72, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return stream_fixed(row + 32, 64, 15, 3, true, failure) && source.push_stream(3, failure) &&
                        signed_array(row, 40, 0, 12, 3, failure) && source.pop_stream(failure) &&
                        source.push_stream(3, failure) && signed_array(row, 48, 4, 16, 3, failure) &&
                        source.pop_stream(failure);
                }, failure)) {
                    return false;
                }
                std::uint64_t flags;
                if (!source.value(header + 88, 4, flags, failure)) {
                    return false;
                }
                if ((flags & 64) == 0 && !array(header + 64, flags >> 7, 16, 3, true, failure)) {
                    return false;
                }
                return source.read_streamed_payload(header + 72, header + 56, failure) &&
                    stream_array(header, 96, 0, 32, 31, 3, true, failure) &&
                    rows(header + 112, 1, 80, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_arrays80(data, failure);
                }, failure);
            }

            /** @brief 03aebaa0：136B私有行的独立载荷、分离描述及有符号32B计数区。 */
            bool graphics_zone_payload136(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t flags;
                if (!source.value(header + 112, 4, flags, failure)) {
                    return false;
                }
                if ((flags & 64) == 0 && !array(header + 88, flags >> 7, 16, 3, true, failure)) {
                    return false;
                }
                return source.read_streamed_payload(header + 96, header + 80, failure) &&
                    source.push_stream(3, failure) && signed_array(header, 120, 68, 32, 31, failure) &&
                    source.pop_stream(failure);
            }

            bool graphics_zone_group144(std::uint64_t header, diagnostics::Failure &failure) {
                return counted_rows(
                    header, 136, 128, 4, 8, 7, true, [&](std::uint64_t slot, diagnostics::Failure &failure) {
                    return rows(slot, 1, 136, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return graphics_zone_payload136(data, failure);
                    }, failure);
                }, failure);
            }

            /** @brief 03aeb490：128B头的两项40B描述及两个stream6数组。 */
            bool graphics_zone_group128(std::uint64_t header, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 2; ++index) {
                    if (!stream_array(header + 16 + index * 40, 32, 8, 1, 255, 6, true, failure)) {
                        return false;
                    }
                }
                return stream_array(header, 96, 8, 32, 3, 6, true, failure) &&
                    stream_array(header, 112, 8, 64, 3, 6, true, failure);
            }

            /** @brief 03aeaaf0：48B内嵌头拥有四种私有描述，顺序由实际声明固定。 */
            bool graphics_zone_group48(std::uint64_t header, diagnostics::Failure &failure) {
                return rows(header,
                           1,
                           232,
                           7,
                           true,
                           [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_arrays232(data, failure);
                },
                           failure) &&
                    rows(header + 8,
                        1,
                        144,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_group144(data, failure);
                },
                        failure) &&
                    counted(header, 24, 16, 4, 64, 3, true, failure) &&
                    rows(header + 32,
                        1,
                        144,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return stream_array(data, 8, 0, 8, 3, 3, true, failure) && graphics_arrays120(data + 24, failure);
                },
                        failure) &&
                    rows(header + 40, 1, 128, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return graphics_zone_group128(data, failure);
                }, failure);
            }

            /** @brief 03aeeb90：368B头中stream3/4/5数组按字段切换，普通引用保留别名语义。 */
            bool graphics_streams368(std::uint64_t header, diagnostics::Failure &failure) {
                if (!stream_array(header, 88, 16, 56, 3, 3, true, failure) ||
                    !stream_array(header, 104, 0, 4, 3, 3, true, failure) ||
                    !stream_array(header, 112, 0, 40, 3, 5, false, failure) ||
                    !stream_array(header, 128, 0, 24, 3, 5, false, failure) ||
                    !stream_array(header, 144, 0, 2, 1, 3, true, failure) ||
                    !stream_typed_rows(header, 152, 12, 11, failure) ||
                    !stream_array(header, 176, 8, 16, 3, 3, true, failure) ||
                    !stream_array(header, 168, 8, 128, 63, 4, true, failure) ||
                    !stream_array(header, 248, 224, 4, 3, 3, true, failure) ||
                    !stream_array(header, 256, 228, 4, 3, 3, true, failure) ||
                    !stream_array(header, 272, 268, 32, 3, 3, true, failure) ||
                    !stream_array(header, 280, 264, 48, 7, 3, true, failure) || !source.push_stream(3, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header + 264, 4, count, failure) ||
                    !array(header + 288, static_cast<std::uint32_t>(count + 31) >> 5, 4, 3, true, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                return stream_array(header, 304, 296, 40, 3, 5, false, failure) &&
                    stream_array(header, 320, 316, 16, 3, 3, true, failure) &&
                    stream_array(header, 328, 296, 4, 3, 3, true, failure) &&
                    stream_array(header, 344, 12, 4, 3, 3, true, failure) &&
                    stream_array(header, 352, 336, 16, 63, 4, true, failure);
            }

            /** @brief 03aee460：384B头的原始区及16B私有行；stream4/5继续由SourceState映射。 */
            bool graphics_streams384(std::uint64_t header, diagnostics::Failure &failure) {
                if (!stream_array(header, 80, 0, 4, 1, 3, true, failure) || !source.push_stream(3, failure) ||
                    !counted_rows(header,
                        88,
                        4,
                        4,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return graphics_record16(row, failure);
                },
                        failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                return stream_array(header, 96, 16, 12, 3, 5, true, failure) &&
                    stream_array(header, 104, 8, 16, 3, 5, false, failure) &&
                    stream_array(header, 128, 12, 1, 0, 3, true, failure) &&
                    stream_array(header, 136, 8, 24, 3, 3, true, failure) &&
                    stream_typed_rows(header, 144, 28, 11, failure) &&
                    stream_array(header, 152, 12, 8, 3, 4, true, failure) &&
                    stream_array(header, 168, 12, 24, 15, 4, true, failure) &&
                    stream_array(header, 184, 24, 8, 3, 4, true, failure) &&
                    stream_array(header, 200, 0, 32, 15, 4, false, failure) &&
                    stream_array(header, 216, 16, 8, 3, 4, true, failure) &&
                    stream_array(header, 248, 4, 72, 3, 5, false, failure) &&
                    stream_array(header, 264, 0, 4, 1, 5, false, failure) &&
                    stream_array(header, 288, 0, 4, 3, 4, true, failure) &&
                    stream_fixed(header + 304, 11520, 3, 3, false, failure) &&
                    stream_array(header, 320, 32, 20, 3, 3, false, failure) &&
                    stream_array(header, 336, 36, 20, 3, 3, false, failure) &&
                    stream_array(header, 352, 40, 84, 3, 3, false, failure) &&
                    stream_array(header, 368, 32, 24, 3, 4, false, failure);
            }

            /** @brief 03aea580：80B头先读取四个普通区，再读取两个stream13区和24B行。 */
            bool graphics_arrays80(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 16, 0, 4, 4, 3, true, failure) &&
                    counted(header, 24, 0, 4, 4, 3, true, failure) && counted(header, 32, 0, 4, 2, 1, true, failure) &&
                    counted(header, 40, 0, 4, 2, 1, true, failure) &&
                    stream_array(header, 48, 4, 2, 3, 13, true, failure) &&
                    stream_array(header, 56, 8, 8, 3, 13, true, failure) &&
                    counted(header, 72, 0, 4, 24, 3, true, failure);
            }

            /** @brief 03aec190：448B头的七个21类引用之后，读取两个stream3原始数组。 */
            bool graphics_images(std::uint64_t header, diagnostics::Failure &failure) {
                for (const auto offset : {0, 8, 16, 24, 384, 392, 400}) {
                    if (!source.read_asset(header + offset, 21, failure)) {
                        return false;
                    }
                }
                return stream_array(header, 416, 408, 16, 0, 3, true, failure) &&
                    stream_array(header, 432, 428, 24, 0, 3, true, failure);
            }

            /** @brief 03aedc30：136B头的图像及原始区，最后数量的左移先按u32回绕。 */
            bool graphics_arrays136(std::uint64_t header, diagnostics::Failure &failure) {
                if (!stream_typed_rows(header, 16, 8, 21, failure) ||
                    !stream_array(header, 24, 4, 52, 3, 3, true, failure) ||
                    !stream_array(header, 40, 32, 28, 3, 3, true, failure) ||
                    !stream_array(header, 48, 32, 40, 3, 3, true, failure) ||
                    !stream_array(header, 64, 56, 2, 1, 3, true, failure) ||
                    !stream_typed_rows(header, 80, 72, 21, failure) ||
                    !stream_array(header, 96, 88, 244, 3, 3, true, failure) ||
                    !counted_rows(header,
                        112,
                        104,
                        4,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 8, 0, 2, 4, 1, true, failure);
                },
                        failure) ||
                    !source.push_stream(3, failure)) {
                    return false;
                }
                std::uint64_t count;
                return source.value(header + 4, 4, count, failure) &&
                    array(header + 120, static_cast<std::uint32_t>(count << 2), 36, 3, true, failure) &&
                    source.pop_stream(failure);
            }

            /** @brief 03b12eb0：16B描述的内层i32数量控制16B范围行，范围差先作u32减法。 */
            bool tactical_spans(std::uint64_t slot, std::size_t count, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 16;
                        std::size_t inner_count;
                        if (!count_i32(row, row + 8, true, inner_count, failure) ||
                            !source.read_fields(row,
                                inner_count,
                                16,
                                7,
                                true,
                                [&](std::uint64_t ranges, diagnostics::Failure &failure) {
                            for (std::size_t item = 0; item < inner_count; ++item) {
                                const auto range = ranges + item * 16;
                                std::uint64_t first, last;
                                if (!source.value(range, 4, first, failure) ||
                                    !source.value(range + 4, 4, last, failure)) {
                                    return false;
                                }
                                const auto length = (static_cast<std::uint32_t>(last - first) >> 3) + 1u;
                                if (!array(range + 8, length, 1, 0, true, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b26750：40B树的+32是presence四槽数组，行内再按普通/shared/private递归。 */
            bool tactical_tree(std::uint64_t header, std::size_t depth, diagnostics::Failure &failure) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_fastfile", "FF24 tactical tree exceeds the serialization nesting limit"};
                    return false;
                }
                return source.read_fields(
                    header + 32, 4, 8, 7, true, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < 4; ++index) {
                        if (!source.read_fields(pointers + index * 8,
                                1,
                                40,
                                7,
                                false,
                                [&](std::uint64_t child, diagnostics::Failure &failure) {
                            return tactical_tree(child, depth + 1, failure);
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b12f80：208B私有图的范围表、嵌套树及原始载荷，保留u32运算回绕。 */
            bool tactical_record(std::uint64_t header, diagnostics::Failure &failure) {
                if (!counted(header, 0, 8, 4, 48, 3, true, failure)) {
                    return false;
                }
                std::uint64_t shared_count;
                if (!source.value(header + 12, 4, shared_count, failure) ||
                    !tactical_spans(header + 24, shared_count, failure)) {
                    return false;
                }
                std::uint64_t table_count;
                if (!source.value(header + 32, 4, table_count, failure) ||
                    !source.read_fields(header + 40,
                        table_count,
                        16,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < table_count; ++index) {
                        const auto row = rows + index * 16;
                        std::uint64_t count;
                        if (!source.value(row, 4, count, failure) || !tactical_spans(row + 8, count, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !array(header + 48, shared_count, 4, 3, true, failure) ||
                    !counted(header, 64, 56, 4, 1, 0, true, failure) ||
                    !array(header + 72, static_cast<std::uint32_t>(shared_count + 7) >> 3, 1, 0, true, failure) ||
                    !array(header + 80, shared_count, 4, 3, true, failure) ||
                    !counted(header, 96, 88, 4, 8, 3, true, failure) ||
                    !array(header + 104, shared_count, 4, 3, true, failure) ||
                    !tactical_tree(header + 112, 0, failure) ||
                    !source.read_fields(header + 152,
                        1,
                        16,
                        7,
                        true,
                        [&](std::uint64_t table, diagnostics::Failure &failure) {
                    return counted(table, 0, 8, 4, 4, 3, true, failure);
                },
                        failure) ||
                    !counted(header, 184, 176, 4, 1, 0, true, failure)) {
                    return false;
                }
                std::uint64_t count;
                return source.value(header + 192, 4, count, failure) &&
                    source.read_fields(
                        header + 200, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 16;
                        std::uint64_t inner_count;
                        if (!source.value(row, 4, inner_count, failure) ||
                            !source.read_fields(row + 8,
                                inner_count,
                                16,
                                7,
                                true,
                                [&](std::uint64_t ranges, diagnostics::Failure &failure) {
                            for (std::size_t item = 0; item < inner_count; ++item) {
                                const auto range = ranges + item * 16;
                                std::uint64_t first, last;
                                if (!source.value(range, 4, first, failure) ||
                                    !source.value(range + 4, 4, last, failure)) {
                                    return false;
                                }
                                const auto length = static_cast<std::uint32_t>(last - first + 1) * 24u;
                                if (!array(range + 8, length, 1, 0, true, failure)) {
                                    return false;
                                }
                            }
                            return true;
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool count_i32(std::uint64_t slot,
                std::uint64_t count_at,
                bool presence,
                std::size_t &count,
                diagnostics::Failure &failure) {
                std::uint64_t pointer;
                if (!source.value(slot, 8, pointer, failure)) {
                    return false;
                }
                count = 0;
                if (!pointer || (!presence && pointer != shared_inline && pointer != private_inline)) {
                    return true;
                }
                std::uint64_t raw_count;
                if (!source.value(count_at, 4, raw_count, failure)) {
                    return false;
                }
                if (raw_count & 0x80000000u) {
                    failure = {"invalid_fastfile", "FF24 world has a negative serialized i32 count"};
                    return false;
                }
                count = static_cast<std::size_t>(raw_count);
                return true;
            }

            bool signed_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                diagnostics::Failure &failure) {
                std::size_t count;
                return count_i32(header + pointer_offset, header + count_offset, true, count, failure) &&
                    array(header + pointer_offset, count, bytes, mask, true, failure);
            }

            /** @brief 03b26570：负i32首字段选择16B叶布局，否则是两个普通/shared/private子树槽。 */
            bool path_tree(std::uint64_t record, std::size_t depth, diagnostics::Failure &failure) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                if (depth >= 256) {
                    failure = {"invalid_fastfile", "FF24 path tree exceeds the serialization nesting limit"};
                    return false;
                }
                std::uint64_t selector;
                if (!source.value(record, 4, selector, failure)) {
                    return false;
                }
                if (selector & 0x80000000u) {
                    return signed_array(record + 8, 8, 0, 4, 3, failure);
                }
                for (std::size_t index = 0; index < 2; ++index) {
                    if (!source.read_fields(record + 8 + index * 8,
                            1,
                            24,
                            7,
                            false,
                            [&](std::uint64_t child, diagnostics::Failure &failure) {
                        return path_tree(child, depth + 1, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03af8e00：48B私有节的i32数组及56B子行；所有外层槽均为presence。 */
            bool navigation_section(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t count;
                return signed_array(header, 8, 0, 40, 3, failure) &&
                    count_i32(header + 24, header + 16, true, count, failure) &&
                    source.read_fields(header + 24,
                        count,
                        56,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 56;
                        if (!signed_array(row, 8, 0, 6, 1, failure) || !signed_array(row, 24, 16, 12, 3, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) &&
                    signed_array(header, 40, 32, 40, 3, failure);
            }

            bool region_pointer(std::uint64_t slot, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, 1, 56, 7, false, [&](std::uint64_t region, diagnostics::Failure &failure) {
                    std::size_t count;
                    return count_i32(region + 48, region + 40, true, count, failure) &&
                        source.read_fields(
                            region + 48, count, 48, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            if (!signed_array(rows + index * 48, 16, 12, 16, 3, failure)) {
                                return false;
                            }
                        }
                        return true;
                    }, failure);
                }, failure);
            }

            bool array(std::uint64_t slot,
                std::size_t count,
                std::size_t bytes,
                std::size_t mask,
                bool presence,
                diagnostics::Failure &failure) {
                std::optional<std::uint64_t> output;
                return source.read_array(slot, count, bytes, mask, presence, output, failure);
            }

            /** @brief 从已读固定头取得原生数量；presence与普通alias保持各自引用政策。 */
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

            /** @brief 03aeb5d0的112B内嵌描述，十二个presence数组按原始顺序读取。 */
            bool light_arrays(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 16, 0, 4, 4, 3, true, failure) &&
                    counted(header, 24, 0, 4, 4, 3, true, failure) && counted(header, 32, 0, 4, 2, 1, true, failure) &&
                    counted(header, 40, 0, 4, 2, 1, true, failure) && counted(header, 48, 0, 4, 24, 3, true, failure) &&
                    counted(header, 56, 0, 4, 4, 3, true, failure) && counted(header, 64, 0, 4, 4, 3, true, failure) &&
                    counted(header, 72, 0, 4, 2, 1, true, failure) && counted(header, 80, 0, 4, 2, 1, true, failure) &&
                    counted(header, 88, 0, 4, 24, 3, true, failure) && counted(header, 96, 4, 4, 2, 1, true, failure) &&
                    counted(header, 104, 8, 4, 8, 7, true, failure);
            }

            /** @brief 03b1f6d0：首数量是i16；16B后续行首脚本索引已在父行内，无子载荷。 */
            bool key_arrays(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t pointer, count;
                if (!source.value(header + 8, 8, pointer, failure)) {
                    return false;
                }
                if (pointer) {
                    if (!source.value(header, 2, count, failure)) {
                        return false;
                    }
                    if (count & 0x8000u) {
                        failure = {"invalid_fastfile", "FF24 world has a negative serialized i16 count"};
                        return false;
                    }
                    if (!array(header + 8, count, 8, 3, true, failure)) {
                        return false;
                    }
                }
                std::uint64_t row_count;
                return source.value(header + 16, 4, row_count, failure) &&
                    source.read_fields(
                        header + 24, row_count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < row_count; ++index) {
                        if (!counted(rows + index * 16, 8, 4, 2, 12, 1, true, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            SourceState &source;
        };
    }

    bool read_collision_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.collision_map(header, failure);
    }
    bool read_common_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.common_map(header, failure);
    }
    bool read_glass_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.glass_map(header, failure);
    }
    bool read_world_collision_fields(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.collision_fields(header, failure);
    }
    bool read_world_dual_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.dual_data(header, failure);
    }
    bool read_ai_paths(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.ai_paths(header, failure);
    }
    bool read_navigation_mesh(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.navigation_mesh(header, failure);
    }
    bool read_ai_region_graphs(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.ai_region_graphs(header, failure);
    }
    bool read_tactical_graph(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.tactical_graph(header, failure);
    }
    bool read_graphics_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.graphics_map(header, failure);
    }
    bool read_graphics_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        GeometryReader reader(source);
        return reader.graphics_zone(header, failure);
    }
}
