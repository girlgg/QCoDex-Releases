#include "structured_configuration.hpp"
#include "structured_table_fields.hpp"
#include "structured_scripts.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using namespace table_fields;

        bool strings(SourceState &source,
            std::uint64_t header,
            std::initializer_list<std::size_t> offsets,
            diagnostics::Failure &failure) {
            for (const auto offset : offsets) {
                if (!source.read_string(header + offset, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool assets(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            std::size_t count_width,
            bool presence,
            bool signed_count,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                count_width,
                8,
                7,
                presence,
                signed_count,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * 8, kind, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 字体03ae6e50：先以u32加1，再按i32扩宽；无额外逻辑对齐。 */
        bool font_bytes(SourceState &source,
            std::uint64_t header,
            std::size_t slot_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            std::uint64_t encoded;
            const auto slot = header + slot_offset;
            if (!source.value(slot, 8, encoded, failure)) {
                return false;
            }
            if (!encoded) {
                return true;
            }
            if (encoded != shared_inline && encoded != private_inline) {
                return source.alias(slot, false, failure);
            }
            std::uint64_t length;
            if (!source.value(header + count_offset, 4, length, failure)) {
                return false;
            }
            const auto count = static_cast<std::uint32_t>(length + 1);
            if (std::bit_cast<std::int32_t>(count) < 0) {
                failure = {"invalid_fastfile", "FF24 font field has a negative byte count"};
                return false;
            }
            std::optional<std::uint64_t> payload;
            return source.read_array(slot, count, 1, 0, false, payload, failure);
        }

        /** @brief 03af0ab0：16B参数行的tag选择48B配置值或8B原始值，两者都是presence。 */
        bool hardware_value(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            std::uint64_t tag;
            if (!source.value(row, 1, tag, failure)) {
                return false;
            }
            if (tag == 1) {
                std::optional<std::uint64_t> payload;
                return source.read_array(row + 8, 1, 8, 7, true, payload, failure);
            }
            if (tag != 0) {
                return true;
            }
            return source.read_fields(row + 8, 1, 48, 7, true, [&](std::uint64_t value, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 3; ++index) {
                    std::uint64_t is_string;
                    if (!source.value(value + 12 + index, 1, is_string, failure)) {
                        return false;
                    }
                    if (is_string && !source.read_string(value + 16 + index * 8, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        bool hardware_values(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                16,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!hardware_value(source, rows + index * 16, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03af01c0：32B条件记录依次拥有16B参数与24B名字记录。 */
        bool hardware_conditions(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                32,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 32;
                    if (!hardware_values(source, row, 8, 0, failure) ||
                        !counted_fields(source,
                            row,
                            24,
                            16,
                            4,
                            24,
                            7,
                            true,
                            false,
                            [&](std::uint64_t names, std::size_t name_count, diagnostics::Failure &failure) {
                        for (std::size_t name = 0; name < name_count; ++name) {
                            if (!source.read_string(names + name * 24, failure)) {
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
                failure);
        }

        /** @brief 同一已读取数组的顺序游标；只用于普通树遍历，不保存执行器状态。 */
        struct RowSequence {
            std::uint64_t rows;
            std::size_t count, next = 0;
        };

        /** @brief 03af05e0：56B树节点；按父节点顺序消费子树，不执行条件表达式。 */
        bool hardware_nodes(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            std::vector<RowSequence> pending;
            const auto append = [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &) {
                if (count) {
                    pending.push_back({rows, count});
                }
                return true;
            };
            if (!counted_fields(source, header, pointer_offset, count_offset, 4, 56, 7, true, false, append, failure)) {
                return false;
            }
            while (!pending.empty()) {
                auto &sequence = pending.back();
                if (sequence.next == sequence.count) {
                    pending.pop_back();
                    continue;
                }
                const auto row = sequence.rows + sequence.next * 56;
                ++sequence.next;
                if (!source.check_cancel(failure) || !hardware_conditions(source, row, 16, 8, failure) ||
                    !counted_fields(source,
                        row,
                        32,
                        24,
                        4,
                        40,
                        7,
                        true,
                        false,
                        [&](std::uint64_t names, std::size_t name_count, diagnostics::Failure &failure) {
                    for (std::size_t name = 0; name < name_count; ++name) {
                        if (!strings(source, names + name * 40, {8, 24}, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !counted_fields(source, row, 48, 40, 4, 56, 7, true, false, append, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03af9ce0：32B布局拥有80B图像描述与32B原始数据行。 */
        bool objective_layout(SourceState &source, std::uint64_t layout, diagnostics::Failure &failure) {
            return counted_fields(source,
                       layout,
                       16,
                       0,
                       4,
                       80,
                       7,
                       true,
                       false,
                       [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 80;
                    if (!source.read_string(row, failure) || !source.read_asset(row + 16, 21, failure)) {
                        return false;
                    }
                }
                return true;
            },
                       failure) &&
                counted_bytes(source, layout, 24, 4, 4, 32, 7, true, false, failure);
        }

        /** @brief 03af9bc0：56B目标描述的名字、布局数组与内嵌32B布局。 */
        bool objective_record(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            return source.read_string(record, failure) &&
                counted_fields(source,
                    record,
                    16,
                    8,
                    4,
                    32,
                    7,
                    true,
                    false,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!objective_layout(source, rows + index * 32, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) &&
                objective_layout(source, record + 24, failure);
        }

        /** @brief 03ae5d80：24B组件条目的原始u32类型键选择presence字节布局。 */
        bool ecs_component(SourceState &source, std::uint64_t component, diagnostics::Failure &failure) {
            std::uint64_t type;
            if (!source.value(component + 8, 4, type, failure)) {
                return false;
            }
            std::size_t bytes, alignment_mask;
            switch (type) {
            case 0xc6718b87:
                bytes = 664;
                alignment_mask = 7;
                break;
            case 0x63c129d9:
                bytes = 24;
                alignment_mask = 7;
                break;
            case 0x46f69c73:
                bytes = 16;
                alignment_mask = 3;
                break;
            case 0x52c74885:
                bytes = 48;
                alignment_mask = 3;
                break;
            case 0xa2918703:
                bytes = 32;
                alignment_mask = 3;
                break;
            default:
                // 原始选择器也不读取未声明类型的指针槽或额外字节。
                return true;
            }
            std::optional<std::uint64_t> payload;
            return source.read_array(component + 16, 1, bytes, alignment_mask, true, payload, failure);
        }

        /** @brief 03ae5ec0：40B实体记录按原始u64数量拥有组件和递归实体数组。 */
        bool ecs_entities(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::vector<RowSequence> pending;
            const auto append = [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &) {
                if (count) {
                    pending.push_back({rows, count});
                }
                return true;
            };
            if (!counted_fields(source, header, 16, 8, 8, 40, 7, true, false, append, failure)) {
                return false;
            }
            while (!pending.empty()) {
                auto &sequence = pending.back();
                if (sequence.next == sequence.count) {
                    pending.pop_back();
                    continue;
                }
                const auto row = sequence.rows + sequence.next * 40;
                ++sequence.next;
                if (!source.check_cancel(failure) ||
                    !counted_fields(source,
                        row,
                        16,
                        8,
                        8,
                        24,
                        7,
                        true,
                        false,
                        [&](std::uint64_t components, std::size_t component_count, diagnostics::Failure &failure) {
                    for (std::size_t component = 0; component < component_count; ++component) {
                        if (!ecs_component(source, components + component * 24, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !counted_fields(source, row, 32, 24, 8, 40, 7, true, false, append, failure)) {
                    return false;
                }
            }
            return true;
        }

    }

    bool read_codcaster_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae22e0：presence的16B字符串对，最后+40为typed115。
        return counted_fields(source,
                   header,
                   16,
                   8,
                   4,
                   16,
                   7,
                   true,
                   false,
                   [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!strings(source, rows + index * 16, {0, 8}, failure)) {
                    return false;
                }
            }
            return true;
        },
                   failure) &&
            source.read_asset(header + 40, 115, failure);
    }

    bool read_key_bindings(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03af1940：三个数量均原始u64；本地字节乘积按64位回绕。
        if (!counted_fields(source,
                header,
                16,
                8,
                8,
                72,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_string(rows + index * 72, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_fields(source,
                header,
                32,
                24,
                8,
                128,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!strings(source, rows + index * 128, {0, 8, 16}, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_bytes(source, header, 48, 40, 8, 1, 0, true, false, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < 8; ++index) {
            if (!source.read_string(header + 64 + index * 8, failure)) {
                return false;
            }
        }
        return true;
    }

    bool read_callout_ping(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae0050：+96 alias是直接来源偏移，键数量是u64，不解释其内容。
        return source.read_string(header + 8, failure) && source.read_asset(header + 40, 21, failure) &&
            source.read_asset(header + 48, 21, failure) && source.read_string(header + 80, failure) &&
            counted_bytes(source, header, 96, 88, 8, 8, 7, false, false, failure);
    }

    bool read_radiant_telemetry(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b00df0：九个presence字段，前六组有4B逻辑对齐，末三组是无额外对齐的字节。
        return counted_bytes(source, header, 16, 8, 4, 112, 3, true, false, failure) &&
            counted_bytes(source, header, 32, 24, 4, 72, 3, true, false, failure) &&
            counted_bytes(source, header, 48, 40, 4, 284, 3, true, false, failure) &&
            counted_bytes(source, header, 64, 56, 4, 328, 3, true, false, failure) &&
            counted_bytes(source, header, 80, 72, 4, 28, 3, true, false, failure) &&
            counted_bytes(source, header, 96, 88, 4, 48, 3, true, false, failure) &&
            counted_bytes(source, header, 112, 104, 4, 1, 0, true, false, failure) &&
            counted_bytes(source, header, 128, 120, 4, 1, 0, true, false, failure) &&
            counted_bytes(source, header, 144, 136, 4, 1, 0, true, false, failure);
    }

    bool read_scenario(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!counted_fields(source,
                header,
                24,
                8,
                4,
                288,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 288;
                if (!strings(source, row, {8, 24}, failure) ||
                    !counted_bytes(source, row, 40, 32, 8, 4, 3, true, false, failure) ||
                    !strings(source, row, {48, 56}, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_fields(source,
                header,
                32,
                12,
                4,
                72,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 72;
                if (!strings(source, row, {8, 16}, failure) ||
                    !counted_bytes(source, row, 32, 24, 4, 8, 7, true, false, failure) ||
                    !source.read_string(row + 40, failure) ||
                    !counted_bytes(source, row, 56, 48, 4, 8, 7, true, false, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_bytes(source, header, 40, 16, 4, 16, 7, true, false, failure)) {
            return false;
        }
        return counted_fields(source,
            header,
            48,
            20,
            4,
            48,
            7,
            false,
            false,
            [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!strings(source, rows + index * 48, {8, 16}, failure)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

    bool read_ai_interaction(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03adba30 / 03adb950：脚本字符串索引已在父行及原始4B数组中，不追加CString。
        return counted_bytes(source, header, 16, 12, 4, 4, 3, true, true, failure) &&
            counted_bytes(source, header, 32, 24, 4, 4, 3, true, true, failure) &&
            counted_bytes(source, header, 48, 40, 4, 4, 3, true, true, failure) &&
            counted_fields(source,
                header,
                64,
                56,
                4,
                48,
                7,
                true,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto embedded = rows + index * 48 + 8;
                if (!source.read_asset(embedded, 101, failure) ||
                    !assets(source, embedded, 16, 8, 4, true, true, 100, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) &&
            source.read_asset(header + 72, 97, failure);
    }

    bool read_game_type(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae8790：两个typed槽与原始字节字段有固定先后关系。
        return strings(source, header, {8, 16, 24}, failure) && source.read_asset(header + 32, 115, failure) &&
            strings(source, header, {40, 48, 56}, failure) && source.read_asset(header + 64, 215, failure) &&
            counted_bytes(source, header, 96, 88, 4, 1, 3, true, true, failure);
    }

    bool read_game_type_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, true, false, 160, failure) &&
            counted_bytes(source, header, 24, 8, 4, 4, 3, true, false, failure);
    }

    bool read_hardware_config(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
                   header,
                   24,
                   16,
                   4,
                   24,
                   7,
                   true,
                   false,
                   [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 24;
                if (!source.read_string(row, failure) ||
                    !counted_fields(source,
                        row,
                        16,
                        8,
                        4,
                        16,
                        7,
                        true,
                        false,
                        [&](std::uint64_t selections, std::size_t selection_count, diagnostics::Failure &failure) {
                    for (std::size_t selection = 0; selection < selection_count; ++selection) {
                        if (!hardware_conditions(source, selections + selection * 16, 8, 4, failure)) {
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
            hardware_nodes(source, header, 40, 32, failure);
    }

    bool read_hardware_configurator_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
            header,
            16,
            12,
            4,
            16,
            7,
            true,
            false,
            [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!counted_fields(source,
                        rows + index * 16,
                        8,
                        4,
                        4,
                        8,
                        7,
                        true,
                        false,
                        [&](std::uint64_t names, std::size_t name_count, diagnostics::Failure &failure) {
                    for (std::size_t name = 0; name < name_count; ++name) {
                        if (!source.read_string(names + name * 8, failure)) {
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
            failure);
    }

    bool read_objective_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
                   header,
                   16,
                   8,
                   4,
                   56,
                   7,
                   true,
                   false,
                   [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!objective_record(source, rows + index * 56, failure)) {
                    return false;
                }
            }
            return true;
        },
                   failure) &&
            objective_record(source, header + 24, failure);
    }

    bool read_font(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return font_bytes(source, header, 24, 16, failure) && font_bytes(source, header, 64, 56, failure);
    }

    bool read_game_type_stat_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
            header,
            16,
            12,
            4,
            40,
            7,
            true,
            false,
            [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!strings(source, rows + index * 40, {0, 32}, failure)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

    bool read_callout_ping_wheel(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        for (std::size_t index = 0; index < 8; ++index) {
            if (!source.read_asset(header + 8 + index * 8, 151, failure)) {
                return false;
            }
        }
        return true;
    }

    bool read_hardware_config_variable(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return strings(source, header, {24, 32, 40}, failure);
    }

    bool read_map_info(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03af4950：u64数量的16B映射行仅在+8包含typed215，脚本对象直接位于根+128。
        return strings(source, header, {8, 16, 24, 32, 40}, failure) && source.read_asset(header + 48, 21, failure) &&
            source.read_string(header + 56, failure) &&
            counted_fields(source,
                header,
                120,
                112,
                8,
                16,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_asset(rows + index * 16 + 8, 215, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) &&
            read_script_object(source, header + 128, failure);
    }

    bool read_map_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, true, false, 179, failure);
    }

    bool read_achievement(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return strings(source, header, {8, 16, 24}, failure) && source.read_asset(header + 40, 21, failure);
    }

    bool read_achievement_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_string(header + 8, failure) && assets(source, header, 24, 16, 4, false, false, 181, failure);
    }

    bool read_material_debug_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_bytes(source, header, 16, 8, 1, 8, 7, true, false, failure);
    }

    bool read_league_play_seasons(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03af2150：所有计数均i32，56B行内还有64B和72B两类原始数组。
        return counted_fields(source,
                   header,
                   16,
                   8,
                   4,
                   56,
                   7,
                   false,
                   true,
                   [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 56;
                if (!counted_bytes(source, row, 32, 28, 4, 64, 7, false, true, failure) ||
                    !counted_bytes(source, row, 48, 40, 4, 72, 7, false, true, failure)) {
                    return false;
                }
            }
            return true;
        },
                   failure) &&
            counted_bytes(source, header, 32, 24, 4, 12, 3, false, true, failure) &&
            counted_bytes(source, header, 48, 40, 4, 16, 7, false, true, failure);
    }

    bool read_setting_context(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_string(header + 8, failure);
    }

    bool read_callout_ping_metadata(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, false, false, 151, failure);
    }

    bool read_project(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, true, false, 192, failure) && source.read_string(header + 24, failure);
    }

    bool read_project_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, true, false, 190, failure);
    }

    bool read_game_mode(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_string(header + 8, failure);
    }

    bool read_storage_file(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return strings(source, header, {16, 24, 32, 40}, failure);
    }

    bool read_ecs_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return ecs_entities(source, header, failure);
    }

    bool read_ai_shoot_styles_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, true, true, 115, failure);
    }

    bool read_operator_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 32, 24, 8, true, false, 221, failure);
    }

    bool read_operator_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 8, true, false, 222, failure) &&
            source.read_asset(header + 40, 21, failure) && source.read_asset(header + 48, 21, failure) &&
            read_script_object(source, header + 56, failure);
    }

    bool read_operator_skin(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03afa200内联根正文；80B头的+48已经包含32B对象，不再读取其固定字节。
        return source.read_asset(header + 40, 21, failure) && read_script_object(source, header + 48, failure);
    }

    bool read_dismemberment(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
                   header,
                   8,
                   24,
                   4,
                   16,
                   7,
                   false,
                   false,
                   [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!counted_fields(source,
                        rows + index * 16,
                        0,
                        8,
                        4,
                        40,
                        7,
                        false,
                        false,
                        [&](std::uint64_t effects, std::size_t effect_count, diagnostics::Failure &failure) {
                    for (std::size_t effect = 0; effect < effect_count; ++effect) {
                        const auto row = effects + effect * 40;
                        if (!source.read_asset(row + 16, 62, failure) || !source.read_asset(row + 24, 62, failure)) {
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
            counted_bytes(source, header, 16, 28, 4, 20, 3, false, false, failure);
    }

    bool read_conversation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_fields(source,
            header,
            16,
            13,
            1,
            40,
            7,
            true,
            false,
            [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!counted_bytes(source, rows + index * 40, 32, 24, 1, 16, 7, true, false, failure)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

    bool read_object_store_project(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return assets(source, header, 16, 8, 4, false, false, 212, failure);
    }

    bool read_object_store_game_mode(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03af9420：两组8B槽各自指向私有8B/16B记录，再从记录中读取typed212。
        for (std::size_t group = 0; group < 2; ++group) {
            if (!counted_fields(source,
                    header,
                    16 + group * 16,
                    8 + group * 16,
                    4,
                    8,
                    7,
                    false,
                    false,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_fields(rows + index * 8,
                            1,
                            group == 0 ? 8 : 16,
                            7,
                            false,
                            [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return source.read_asset(record + group * 8, 212, failure);
                    },
                            failure)) {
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
    }

    bool read_hardware_config_variable_group(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return hardware_values(source, header, 16, 8, failure);
    }

    bool read_generic_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae8fb0：三组16B行分别引用不同kind，不把头键当作指令或名字匹配。
        if (!source.read_string(header + 16, failure) || !source.read_asset(header + 24, 248, failure)) {
            return false;
        }
        for (const auto &[pointer_offset, count_offset, kind] :
            {std::array<std::uint32_t, 3>{40, 36, 9}, {56, 48, 119}, {72, 64, 62}}) {
            if (!counted_fields(source,
                    header,
                    pointer_offset,
                    count_offset,
                    4,
                    16,
                    7,
                    false,
                    false,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * 16 + 8, kind, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure)) {
                return false;
            }
        }
        return read_script_object(source, header + 88, failure);
    }

    bool read_download_group_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_bytes(source, header, 24, 8, 4, 16, 7, true, false, failure) &&
            counted_bytes(source, header, 32, 12, 4, 16, 7, true, false, failure) &&
            counted_bytes(source, header, 40, 16, 4, 8, 7, true, false, failure);
    }

    bool read_execution_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        for (const auto offset : {56u, 72u, 88u}) {
            if (!source.read_asset(header + offset, 117, failure)) {
                return false;
            }
        }
        for (const auto offset : {104u, 112u, 120u}) {
            if (!source.read_asset(header + offset, 127, failure)) {
                return false;
            }
        }
        return true;
    }

    bool read_carry_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_asset(header + 16, 9, failure) && source.read_asset(header + 24, 9, failure) &&
            source.read_asset(header + 32, 58, failure);
    }

    bool read_bone_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b237d0：i32数量的原始4B脚本索引，原hook不读取额外BODY。
        return counted_bytes(source, header, 16, 8, 4, 4, 3, false, true, failure);
    }

    bool read_ragdoll_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_asset(header + 8, 3, failure) && source.read_asset(header + 472, 3, failure) &&
            counted_bytes(source, header, 488, 480, 1, 1, 0, true, false, failure) &&
            source.read_asset(header + 496, 3, failure);
    }

    bool read_physics_bone_graph(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_bytes(source, header, 8, 24, 2, 16, 3, true, false, failure) &&
            counted_bytes(source, header, 16, 26, 2, 2, 1, true, false, failure) &&
            counted_fields(source,
                header,
                32,
                40,
                2,
                24,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!counted_bytes(source, rows + index * 24, 8, 16, 2, 4, 3, true, false, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure);
    }

    bool read_weapon_trigger(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b1eed0内联根正文，只有两个typed90；不把pointer wrapper当独立record。
        return source.read_asset(header + 24, 90, failure) && source.read_asset(header + 32, 90, failure);
    }

    bool read_volumetric_cloud(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        for (const auto offset : {8u, 16u, 24u}) {
            if (!source.read_asset(header + offset, 21, failure)) {
                return false;
            }
        }
        return true;
    }

    bool read_light_state(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return strings(source, header, {104, 112, 120}, failure);
    }

    bool read_weapon_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!source.read_asset(header + 24, 9, failure) || !source.read_string(header + 32, failure)) {
            return false;
        }
        // 03b1b6b0 / 03ade940以read_header=false遍历父头内各17个指针，不再读槽数组字节。
        for (std::size_t index = 0; index < 17; ++index) {
            if (!source.read_asset(header + 40 + index * 8, 60, failure)) {
                return false;
            }
        }
        for (std::size_t index = 0; index < 17; ++index) {
            if (!source.read_asset(header + 176 + index * 8, 164, failure)) {
                return false;
            }
        }
        for (std::size_t index = 0; index < 7; ++index) {
            if (!source.read_asset(header + 312 + index * 8, 21, failure)) {
                return false;
            }
        }
        return strings(source, header, {408, 424}, failure) && source.read_asset(header + 448, 118, failure) &&
            read_script_object(source, header + 456, failure);
    }

    bool read_attachment_blueprint(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!source.read_string(header + 8, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < 4; ++index) {
            if (!source.read_asset(header + 16 + index * 8, 9, failure)) {
                return false;
            }
        }
        for (std::size_t index = 0; index < 6; ++index) {
            if (!source.read_asset(header + 48 + index * 8, 21, failure)) {
                return false;
            }
        }
        if (!source.read_string(header + 96, failure) || !source.read_asset(header + 104, 21, failure) ||
            !source.read_asset(header + 120, 73, failure) || !source.read_asset(header + 136, 233, failure) ||
            !source.read_asset(header + 152, 93, failure) || !source.read_asset(header + 168, 9, failure) ||
            !source.read_asset(header + 184, 105, failure) || !source.read_asset(header + 192, 105, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < 4; ++index) {
            if (!source.read_asset(header + 208 + index * 8, 81, failure)) {
                return false;
            }
        }
        return strings(source, header, {248, 272, 288, 296}, failure) &&
            source.read_asset(header + 312, 115, failure) && read_script_object(source, header + 320, failure);
    }

    bool read_moving_platform(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03af8590内联根正文，父72B头内已有typed111槽。
        return source.read_asset(header + 24, 111, failure);
    }

    bool read_time_lapse_sky(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03aeb230：两张独立图像表与 16B 记录使用同一文件计数，记录成员仍保留原样。
        if (!assets(source, header, 24, 8, 4, true, false, 21, failure) ||
            !assets(source, header, 32, 8, 4, true, false, 21, failure) ||
            !counted_bytes(source, header, 40, 8, 4, 16, 3, true, false, failure)) {
            return false;
        }
        source.describe_field(header + 8, "sample_count");
        source.describe_field(header + 24, "image_table_0", "sample_count");
        source.describe_field(header + 32, "image_table_1", "sample_count");
        source.describe_field(header + 40, "sample_records", "sample_count");
        return true;
    }

    bool read_motion_matching_features(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return counted_bytes(source, header, 16, 12, 4, 24, 3, true, false, failure);
    }

    bool read_motion_matching_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_asset(header + 24, 171, failure) &&
            counted_bytes(source, header, 32, 12, 4, 1, 0, true, false, failure) &&
            assets(source, header, 40, 16, 2, true, false, 7, failure);
    }

    bool read_scriptable_variant(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b09e90：+40的16B行内+8直接tail-call typed62，无私有固定头追加读取。
        return source.read_asset(header + 16, 184, failure) &&
            counted_bytes(source, header, 32, 28, 4, 8, 7, true, false, failure) &&
            counted_fields(source,
                header,
                40,
                28,
                4,
                16,
                7,
                true,
                false,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 16;
                if (!source.read_string(row, failure) || !source.read_asset(row + 8, 62, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) &&
            counted_bytes(source, header, 56, 48, 4, 8, 7, true, false, failure) &&
            counted_bytes(source, header, 64, 48, 4, 8, 7, true, false, failure) &&
            counted_bytes(source, header, 80, 72, 4, 8, 7, true, false, failure) &&
            assets(source, header, 88, 72, 4, true, false, 9, failure);
    }

    bool read_reactive_operator(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b02020 / 03b015e0是typed199/238数组包装，保留四组独立的i32计数。
        return assets(source, header, 16, 8, 4, true, true, 199, failure) &&
            assets(source, header, 32, 24, 4, true, true, 199, failure) &&
            assets(source, header, 48, 40, 4, true, true, 238, failure) &&
            assets(source, header, 64, 56, 4, true, true, 238, failure) && source.read_asset(header + 72, 95, failure);
    }

    bool read_weather_volume(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b1f560内联64B根正文。
        return source.read_asset(header + 8, 21, failure);
    }

}
