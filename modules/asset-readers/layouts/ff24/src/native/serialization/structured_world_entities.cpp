#include "structured_world_entities.hpp"
#include "structured_world_geometry.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用SourceState读取地图实体与效果私有结构，不拥有第二份来源或上下文。 */
        class EntityReader {
        public:
            explicit EntityReader(SourceState &source) : source(source) {}

            /** @brief 03af3320：2928B map_ents固定头之后，严格按声明次序消费私有实体区。 */
            bool map_entities(std::uint64_t header, diagnostics::Failure &failure) {
                if (!entity_prefix(header + 8, failure) || !read_world_collision_fields(source, header + 72, failure) ||
                    !counted(header, 176, 168, 4, 32, 3, true, failure) || !script_rows56(header + 184, failure) ||
                    !script_rows168(header + 200, failure) || !counted(header, 224, 216, 4, 1, 15, true, failure) ||
                    !fields(header,
                        240,
                        232,
                        4,
                        56,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 32, 3, failure);
                },
                        failure) ||
                    !typed_counted(header, 256, 248, 4, 48, true, failure) ||
                    !counted(header, 264, 160, 4, 8, 3, true, failure) ||
                    !typed_counted(header, 280, 276, 4, 137, true, failure) ||
                    !dual_pointer(header + 288, true, failure) ||
                    !fields(header,
                        304,
                        296,
                        4,
                        56,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 24, 9, failure) &&
                        source.read_script_string_index(row + 32, failure) && source.read_asset(row + 40, 7, failure) &&
                        source.read_script_string_index(row + 48, failure);
                },
                        failure) ||
                    !counted(header, 328, 324, 2, 2, 1, true, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 2; ++index) {
                    if (!source.read_fields(header + 872 + index * 8,
                            1,
                            56,
                            7,
                            false,
                            [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return shared_group56(data, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < 2; ++index) {
                    if (!source.read_fields(header + 888 + index * 8,
                            1,
                            16,
                            7,
                            false,
                            [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return index_groups(data, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                if (!nested_indices(header + 912, failure) || !nested_indices(header + 928, failure) ||
                    !fields(header,
                        952,
                        944,
                        4,
                        8,
                        3,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_script_string_index(row, failure);
                },
                        failure) ||
                    !scriptable_instances(header + 960, failure) || !entity_sets(header + 1456, failure) ||
                    !scriptable_groups(header + 1352, failure) || !named_groups(header + 1424, failure) ||
                    !typed_counted(header, 1584, 1592, 4, 77, true, failure) ||
                    !typed_counted(header, 1600, 1608, 4, 103, true, failure) ||
                    !typed_counted(header, 1616, 1624, 4, 102, true, failure) ||
                    !typed_counted(header, 1632, 1640, 4, 77, true, failure) ||
                    !typed_counted(header, 1648, 1656, 4, 103, true, failure) ||
                    !typed_counted(header, 1664, 1672, 4, 102, true, failure) ||
                    !entity_effects(header + 1680, failure) ||
                    !fields(header,
                        1880,
                        1872,
                        2,
                        12,
                        3,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_script_string_index(row, failure) &&
                        source.read_script_string_index(row + 4, failure);
                },
                        failure) ||
                    !fields(header,
                        1896,
                        1888,
                        4,
                        4,
                        3,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_script_string_index(row, failure);
                },
                        failure) ||
                    !script_rows40(header + 1904, failure) ||
                    !fields(header,
                        1928,
                        1924,
                        4,
                        80,
                        7,
                        false,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 32, 10, failure) && array(row + 40, 1, 28, 3, false, failure);
                },
                        failure) ||
                    !fields(header,
                        1944,
                        1936,
                        4,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return fields(row, 0, 8, 4, 104, 7, true, [&](std::uint64_t child, diagnostics::Failure &failure) {
                        return source.read_asset(child + 64, 11, failure) &&
                            source.read_asset(child + 72, 132, failure);
                    }, failure);
                },
                        failure) ||
                    !entity_ai_rows(header + 1952, failure) || !counted(header, 1976, 1968, 4, 32, 7, true, failure) ||
                    !counted(header, 1992, 1984, 4, 20, 3, true, failure) ||
                    !counted(header, 2008, 2000, 4, 8, 3, true, failure) ||
                    !counted(header, 2024, 2016, 4, 16, 3, true, failure) ||
                    !fields(header,
                        2040,
                        2032,
                        4,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_string(row, failure);
                },
                        failure) ||
                    !fields(header,
                        2056,
                        2048,
                        4,
                        536,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return entity_mesh536(row, failure);
                },
                        failure) ||
                    !counted(header, 2072, 2064, 4, 4, 3, true, failure) ||
                    !fields(header,
                        2088,
                        2080,
                        4,
                        32,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 24, 20, 4, 24, 3, false, failure);
                },
                        failure) ||
                    !fields(header,
                        2104,
                        2096,
                        4,
                        72,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 48, 40, 4, 3, 0, false, failure) &&
                        counted(row, 64, 56, 4, 1, 0, false, failure);
                },
                        failure) ||
                    !counted(header, 2120, 2112, 4, 8, 3, true, failure) ||
                    !fields(header,
                        2136,
                        2128,
                        4,
                        48,
                        7,
                        false,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_string(row, failure) && counted(row, 40, 32, 4, 36, 3, true, failure);
                },
                        failure) ||
                    !dual_pointer(header + 2168, true, failure) ||
                    !typed_counted(header, 2184, 2180, 4, 78, false, failure) ||
                    !typed_counted(header, 2200, 2196, 4, 159, false, failure) ||
                    !counted(header, 2208, 2192, 4, 4, 3, false, failure) ||
                    !stream_array(header, 2264, 2192, 948, 3, 14, false, failure) ||
                    !counted(header, 2272, 2192, 4, 8, 3, true, failure) ||
                    !stream_array(header, 2280, 2232, 36, 3, 14, false, failure) ||
                    !counted(header, 2288, 2232, 4, 16, 3, true, failure)) {
                    return false;
                }
                std::uint64_t count_a;
                std::uint64_t count_b;
                if (!source.value(header + 2240, 4, count_a, failure) ||
                    !source.value(header + 2236, 4, count_b, failure) ||
                    !array(header + 2296, static_cast<std::uint32_t>(count_a + count_b), 2, 1, true, failure) ||
                    !counted(header, 2304, 2244, 4, 2, 1, true, failure) ||
                    !stream_array(header, 2312, 2216, 24, 3, 14, false, failure) ||
                    !stream_array(header, 2320, 2128, 36, 3, 14, false, failure) ||
                    !entity_mesh536(header + 2328, failure) || !counted(header, 2864, 2252, 4, 36, 3, true, failure) ||
                    !counted(header, 2872, 2192, 4, 28, 3, true, failure) ||
                    !stream_array(header, 2880, 2256, 16, 3, 3, true, failure) ||
                    !stream_array(header, 2888, 2260, 2, 3, 3, true, failure)) {
                    return false;
                }
                return source.read_fields(
                    header + 2920, 1, 56, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return counted(data, 16, 0, 4, 16, 0, true, failure) &&
                        counted(data, 24, 4, 4, 16, 0, true, failure) &&
                        counted(data, 32, 8, 4, 34, 1, true, failure) &&
                        counted(data, 40, 12, 4, 4, 3, true, failure) && counted(data, 48, 0, 4, 4, 3, true, failure);
                }, failure);
            }

            /** @brief 03af47e0内联正文把296B根头的+16视为03ae18f0的272B私有头。 */
            bool entity_zone(std::uint64_t root, diagnostics::Failure &failure) {
                const auto header = root + 16;
                if (!counted(header, 8, 0, 4, 12, 3, false, failure) ||
                    !counted(header, 24, 16, 4, 32, 3, false, failure) ||
                    !counted(header, 40, 32, 4, 20, 3, false, failure) ||
                    !counted(header, 56, 48, 4, 1, 0, true, failure) ||
                    !counted(header, 64, 0, 4, 2, 1, true, failure) ||
                    !counted(header, 72, 0, 4, 4, 3, true, failure) ||
                    !counted(header, 80, 0, 4, 12, 3, true, failure) ||
                    !counted(header, 88, 0, 4, 4, 3, true, failure) ||
                    !counted(header, 96, 0, 4, 4, 3, true, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header, 4, count, failure) ||
                    !array(header + 104, static_cast<std::uint32_t>(count + 7) >> 3, 1, 0, true, failure) ||
                    !array(header + 112, count, 2, 1, true, failure) ||
                    !array(header + 120, count, 4, 3, true, failure) ||
                    !array(header + 128, count, 2, 1, true, failure) ||
                    !array(header + 136, count, 2, 1, true, failure) ||
                    !typed_array(header + 144, count, 39, failure) ||
                    !array(header + 152, count, 24, 3, true, failure) ||
                    !counted(header, 168, 160, 4, 8, 7, true, failure) ||
                    !array(header + 176, count, 2, 1, true, failure) ||
                    !counted(header, 192, 184, 4, 52, 3, true, failure) ||
                    !counted(header, 208, 200, 4, 12, 3, true, failure) ||
                    !array(header + 216, count, 2, 1, true, failure) ||
                    !counted(header, 232, 224, 4, 16, 7, true, failure) ||
                    !array(header + 240, count, 2, 1, true, failure) ||
                    !source.read_fields(header + 248,
                        count,
                        8,
                        7,
                        true,
                        [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!array(pointers + index * 8, 1, 28, 3, false, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !dual_pointer(header + 256, true, failure)) {
                    return false;
                }
                return array(header + 264, count, 2, 0, true, failure);
            }

            bool effect_map(std::uint64_t header, diagnostics::Failure &failure) {
                if (!effect_definitions(header + 16, failure) || !effect_runtime_arrays(header + 56, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < 1536; ++index) {
                    if (!source.read_asset(header + 208 + index * 8, 134, failure)) {
                        return false;
                    }
                }
                return true;
            }

        private:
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

            bool typed_counted(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t width,
                std::uint32_t kind,
                bool presence,
                diagnostics::Failure &failure) {
                return fields(header,
                    pointer_offset,
                    count_offset,
                    width,
                    8,
                    7,
                    presence,
                    [&](std::uint64_t slot, diagnostics::Failure &failure) {
                    return source.read_asset(slot, kind, failure);
                },
                    failure);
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

            bool dual_pointer(std::uint64_t slot, bool presence, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, 1, 24, 7, presence, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return read_world_dual_data(source, data, failure);
                }, failure);
            }

            bool entity_prefix(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 24, 0, 4, 4, 3, true, failure) &&
                    counted(header, 32, 4, 4, 8, 7, true, failure) && counted(header, 40, 8, 4, 16, 3, true, failure) &&
                    counted(header, 48, 12, 4, 12, 3, true, failure) && counted(header, 56, 16, 4, 1, 0, true, failure);
            }

            /** @brief 03b0f6b0：56B头中的三个u32及16B附加字段的+8属于本FF的ScriptString表。 */
            bool script_rows56(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 2, 56, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_script_string_index(row + 4, failure) &&
                        source.read_script_string_index(row + 8, failure) &&
                        source.read_script_string_index(row + 12, failure) &&
                        fields(row, 48, 40, 4, 16, 7, true, [&](std::uint64_t field, diagnostics::Failure &failure) {
                        return source.read_script_string_index(field + 8, failure);
                    }, failure);
                }, failure);
            }

            /** @brief 03b0f910：16B组内联u16数量的168B记录，逐项修正+8/+12/+16/+20的原FF索引。 */
            bool script_rows168(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 2, 16, 7, true, [&](std::uint64_t group, diagnostics::Failure &failure) {
                    return fields(group, 8, 0, 2, 168, 3, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                        return source.read_script_string_index(row + 8, failure) &&
                            source.read_script_string_index(row + 12, failure) &&
                            source.read_script_string_index(row + 16, failure) &&
                            source.read_script_string_index(row + 20, failure);
                    }, failure);
                }, failure);
            }

            /** @brief 03b0a4c0：40B记录的+24/+28/+32是原FF的ScriptString索引。 */
            bool script_rows40(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 2, 40, 3, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_script_string_index(row + 24, failure) &&
                        source.read_script_string_index(row + 28, failure) &&
                        source.read_script_string_index(row + 32, failure);
                }, failure);
            }

            /** @brief 03b0ede0的第二数组为原生共享引用，第一数组仅以非零表示内联。 */
            bool shared_group24(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 0, 16, 4, 8, 3, true, failure) &&
                    counted(header, 8, 16, 4, 24, 3, false, failure);
            }

            bool shared_group56(std::uint64_t header, diagnostics::Failure &failure) {
                return source.read_fields(header,
                           1,
                           24,
                           7,
                           false,
                           [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return shared_group24(data, failure);
                },
                           failure) &&
                    counted(header, 8, 40, 4, 4, 3, true, failure);
            }

            bool index_groups(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 4, 16, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 0, 8, 4, 4, 3, true, failure);
                }, failure);
            }

            /** @brief 03af1810：两层16B描述后读取u32索引，不把固定头里的script索引当字符串。 */
            bool nested_indices(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 0, 8, 4, 16, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return fields(row, 0, 8, 4, 16, 7, true, [&](std::uint64_t child, diagnostics::Failure &failure) {
                        return counted(child, 0, 8, 4, 4, 3, true, failure);
                    }, failure);
                }, failure);
            }

            /** @brief 03b09d50：40B记录拥有8B区与2B区，随后才读取共享双区头。 */
            bool instance_ranges(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           0,
                           16,
                           4,
                           40,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 16, 32, 4, 8, 3, true, failure) && counted(row, 24, 32, 4, 2, 1, true, failure);
                },
                           failure) &&
                    dual_pointer(header + 8, true, failure);
            }

            /** @brief 03b09220：392B私有头的资产引用、索引层次和范围区保持原始读取顺序。 */
            bool scriptable_instances(std::uint64_t header, diagnostics::Failure &failure) {
                if (!fields(header,
                        72,
                        4,
                        4,
                        72,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row, 77, failure);
                },
                        failure) ||
                    !nested_indices(header + 80, failure) || !counted(header, 232, 228, 4, 8, 3, true, failure) ||
                    !counted(header, 248, 244, 4, 8, 3, true, failure) ||
                    !source.read_fields(header + 256,
                        1,
                        24,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return shared_group24(data, failure);
                },
                        failure) ||
                    !counted(header, 272, 264, 4, 16, 3, true, failure)) {
                    return false;
                }
                const auto indices = header + 280;
                return counted(indices, 8, 0, 4, 16, 3, true, failure) &&
                    counted(indices, 24, 16, 4, 8, 3, true, failure) &&
                    counted(indices, 40, 32, 4, 8, 3, true, failure) && instance_ranges(header + 336, failure) &&
                    counted(header, 360, 368, 1, 12, 3, true, failure);
            }

            bool named_groups(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 2, 32, 7, true, failure) &&
                    counted(header, 24, 16, 2, 8, 7, true, failure);
            }

            bool scriptable_groups(std::uint64_t header, diagnostics::Failure &failure) {
                return counted(header, 8, 0, 1, 16, 7, true, failure) &&
                    fields(header,
                        24,
                        16,
                        1,
                        24,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_asset(row + 8, 77, failure);
                },
                        failure) &&
                    counted(header, 40, 32, 2, 16, 7, true, failure) &&
                    counted(header, 56, 48, 2, 32, 7, true, failure);
            }

            /** @brief 03b0f390：40B私有记录的u8/u16计数不可扩大成u32字段。 */
            bool entity_set_record40(std::uint64_t row, diagnostics::Failure &failure) {
                return source.read_string(row, failure) && counted(row, 16, 11, 1, 32, 3, true, failure) &&
                    fields(row, 32, 24, 1, 32, 7, true, [&](std::uint64_t child, diagnostics::Failure &failure) {
                    return counted(child, 8, 2, 2, 2, 1, true, failure) &&
                        counted(child, 24, 16, 2, 2, 1, true, failure);
                }, failure);
            }

            /** @brief 03b0f520：72B行的32B子行额外字节数借用所属128B头的u8字段。 */
            bool entity_set_record72(std::uint64_t row, std::uint64_t owner, diagnostics::Failure &failure) {
                return fields(row,
                           16,
                           8,
                           2,
                           40,
                           7,
                           true,
                           [&](std::uint64_t child, diagnostics::Failure &failure) {
                    return entity_set_record40(child, failure);
                },
                           failure) &&
                    counted(row, 32, 24, 2, 2, 1, true, failure) &&
                    fields(row,
                        48,
                        40,
                        2,
                        32,
                        7,
                        true,
                        [&](std::uint64_t child, diagnostics::Failure &failure) {
                    std::uint64_t bytes;
                    return source.read_string(child, failure) && source.value(owner, 1, bytes, failure) &&
                        array(child + 16, bytes, 1, 0, true, failure);
                },
                        failure) &&
                    nested_indices(row + 56, failure);
            }

            bool entity_sets(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header,
                           8,
                           0,
                           1,
                           56,
                           7,
                           true,
                           [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_string(row, failure);
                },
                           failure) &&
                    counted(header, 24, 16, 2, 20, 3, true, failure) &&
                    fields(header,
                        40,
                        32,
                        2,
                        16,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 8, 0, 1, 2, 1, true, failure);
                },
                        failure) &&
                    fields(header,
                        56,
                        48,
                        2,
                        72,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return entity_set_record72(row, header, failure);
                },
                        failure) &&
                    counted(header, 72, 64, 2, 4, 3, true, failure) &&
                    source.read_fields(
                        header + 120, 1, 16, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return nested_indices(data, failure);
                }, failure);
            }

            /** @brief 03b0af40：48B头的64B行拥有普通共享240B描述和独立193类引用。 */
            bool effect_links(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 0, 24, 2, 64, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return source.read_fields(row + 8,
                               1,
                               240,
                               7,
                               false,
                               [&](std::uint64_t data, diagnostics::Failure &failure) {
                        return source.read_asset(data + 8, 217, failure) && source.read_asset(data + 24, 162, failure);
                    },
                               failure) &&
                        source.read_asset(row + 48, 193, failure);
                }, failure);
            }

            bool effect_link_pointer(std::uint64_t slot, diagnostics::Failure &failure) {
                return source.read_fields(slot, 1, 48, 7, true, [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return effect_links(data, failure);
                }, failure);
            }

            /** @brief 03ae1440：192B内嵌实体效果头，各数组记录在+32有同一个私有描述指针。 */
            bool entity_effects(std::uint64_t header, diagnostics::Failure &failure) {
                if (!fields(header,
                        8,
                        0,
                        4,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure) && source.read_asset(row + 48, 62, failure);
                },
                        failure) ||
                    !dual_pointer(header + 16, true, failure) || !counted(header, 32, 24, 4, 4, 3, true, failure) ||
                    !fields(header,
                        48,
                        40,
                        4,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure) && source.read_asset(row + 48, 62, failure);
                },
                        failure) ||
                    !fields(header,
                        64,
                        56,
                        4,
                        56,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure);
                },
                        failure) ||
                    !fields(header,
                        80,
                        72,
                        4,
                        48,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure);
                },
                        failure) ||
                    !fields(header,
                        96,
                        88,
                        4,
                        64,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure);
                },
                        failure) ||
                    !fields(header,
                        112,
                        104,
                        4,
                        456,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure);
                },
                        failure) ||
                    !dual_pointer(header + 120, true, failure) ||
                    !fields(header,
                        136,
                        128,
                        4,
                        56,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return effect_link_pointer(row + 32, failure) && source.read_asset(row + 40, 62, failure);
                },
                        failure) ||
                    !dual_pointer(header + 144, true, failure) || !counted(header, 160, 152, 4, 36, 3, true, failure)) {
                    return false;
                }
                return counted(header, 176, 168, 4, 2, 1, true, failure);
            }

            bool entity_ai_rows(std::uint64_t header, diagnostics::Failure &failure) {
                return fields(header, 8, 0, 4, 64, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 24, 40, 4, 16, 7, true, failure) && source.read_asset(row + 56, 65, failure);
                }, failure);
            }

            /** @brief 03b160d0：536B私有几何头及72/24/96B行，原始字节保持在SourceState。 */
            bool entity_mesh536(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.read_string(header, failure) || !source.read_string(header + 24, failure) ||
                    !source.read_string(header + 32, failure) || !counted(header, 56, 52, 4, 4, 3, true, failure) ||
                    !counted(header, 72, 64, 4, 4, 3, true, failure) ||
                    !counted(header, 88, 80, 4, 4, 3, true, failure) ||
                    !source.read_fields(header + 104,
                        1,
                        104,
                        7,
                        true,
                        [&](std::uint64_t data, diagnostics::Failure &failure) {
                    return counted(data, 96, 88, 4, 52, 3, false, failure);
                },
                        failure) ||
                    !counted(header, 120, 112, 4, 64, 3, true, failure) ||
                    !counted(header, 136, 128, 4, 12, 3, true, failure) ||
                    !counted(header, 144, 132, 4, 2, 1, true, failure) ||
                    !counted(header, 248, 236, 4, 4, 3, true, failure) ||
                    !counted(header, 264, 256, 4, 1, 0, true, failure) ||
                    !fields(header,
                        272,
                        240,
                        4,
                        72,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 16, 12, 4, 1, 0, true, failure) &&
                        counted(row, 32, 24, 4, 1, 0, true, failure) && counted(row, 48, 40, 4, 4, 3, true, failure) &&
                        counted(row, 64, 56, 4, 1, 0, true, failure);
                },
                        failure) ||
                    !counted(header, 384, 372, 4, 4, 3, true, failure) ||
                    !counted(header, 400, 392, 4, 1, 0, true, failure) ||
                    !fields(header,
                        408,
                        376,
                        4,
                        24,
                        7,
                        true,
                        [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 16, 8, 4, 2, 0, true, failure);
                },
                        failure) ||
                    !counted(header, 496, 484, 4, 4, 3, true, failure) ||
                    !counted(header, 512, 504, 4, 1, 0, true, failure)) {
                    return false;
                }
                return fields(header, 520, 488, 4, 96, 7, true, [&](std::uint64_t row, diagnostics::Failure &failure) {
                    return counted(row, 56, 52, 4, 1, 0, true, failure) &&
                        counted(row, 72, 64, 4, 1, 0, true, failure) && counted(row, 88, 48, 4, 1, 0, true, failure);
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

            /** @brief 03ae76d0：40B内嵌描述先拥有120B定义行，再读取4B区及stream11计数区。 */
            bool effect_definitions(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header, 4, count, failure) ||
                    !source.read_fields(header + 8,
                        count,
                        120,
                        7,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 120;
                        if (!source.read_asset(row + 40, 3, failure) || !source.read_asset(row + 24, 11, failure) ||
                            !source.read_asset(row + 32, 11, failure)) {
                            return false;
                        }
                        for (std::size_t effect = 0; effect < 4; ++effect) {
                            if (!source.read_asset(row + 48 + effect * 8, 62, failure)) {
                                return false;
                            }
                        }
                    }
                    return true;
                },
                        failure) ||
                    !counted(header, 24, 16, 4, 4, 1, true, failure) || !source.push_stream(11, failure)) {
                    return false;
                }
                return array(header + 32, count, 4, 3, true, failure) && source.pop_stream(failure);
            }

            bool runtime_array(std::uint64_t header,
                std::size_t pointer_offset,
                std::size_t count_offset,
                std::size_t bytes,
                std::size_t mask,
                diagnostics::Failure &failure) {
                if (!source.push_stream(11, failure)) {
                    return false;
                }
                return counted(header, pointer_offset, count_offset, 4, bytes, mask, true, failure) &&
                    source.pop_stream(failure);
            }

        public:
            /** @brief 03ae7840：136B内嵌头的原生stream11数组不消费BODY，普通数组仍在调用者流。 */
            bool effect_runtime_arrays(std::uint64_t header, diagnostics::Failure &failure) {
                if (!runtime_array(header, 32, 0, 32, 3, failure) || !runtime_array(header, 40, 0, 32, 3, failure) ||
                    !runtime_array(header, 48, 0, 40, 3, failure) || !runtime_array(header, 56, 16, 4, 1, failure) ||
                    !counted(header, 64, 0, 4, 2, 0, true, failure) || !runtime_array(header, 72, 4, 4, 3, failure) ||
                    !source.push_stream(11, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header, 4, count, failure) ||
                    !array(header + 80, static_cast<std::uint32_t>(count + 15) & 0xfffffff0u, 1, 15, true, failure) ||
                    !source.pop_stream(failure) || !source.push_stream(11, failure) ||
                    !array(header + 88, static_cast<std::uint32_t>(count + 3) & 0xfffffffcu, 4, 15, true, failure) ||
                    !source.pop_stream(failure)) {
                    return false;
                }
                return counted(header, 96, 24, 4, 4, 1, true, failure) &&
                    counted(header, 120, 112, 4, 56, 3, true, failure) &&
                    counted(header, 128, 112, 4, 2, 1, true, failure);
            }

        private:
            SourceState &source;
        };
    }

    bool read_effect_map(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        EntityReader reader(source);
        return reader.effect_map(header, failure);
    }

    bool read_map_entities(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        EntityReader reader(source);
        return reader.map_entities(header, failure);
    }

    bool read_map_entity_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        EntityReader reader(source);
        return reader.entity_zone(header, failure);
    }

    bool read_world_effect_runtime_arrays(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        EntityReader reader(source);
        return reader.effect_runtime_arrays(header, failure);
    }
}
