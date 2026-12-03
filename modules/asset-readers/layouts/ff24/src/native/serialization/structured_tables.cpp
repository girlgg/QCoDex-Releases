#include "structured_tables.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using namespace table_fields;

        /** @brief 03b11910：type及数量已在40B列头中；默认分支也是CString槽数组。 */
        bool table_column(SourceState &source, std::uint64_t column, diagnostics::Failure &failure) {
            for (const auto offset : {8u, 16u, 24u}) {
                if (!counted_bytes(source, column, offset, 4, 2, 2, 1, false, false, failure)) {
                    return false;
                }
            }
            std::uint64_t type;
            if (!source.value(column, 1, type, failure)) {
                return false;
            }
            switch (type) {
            case 2:
            case 5:
            case 6:
            case 7:
                return counted_bytes(source, column, 32, 2, 2, 8, 7, false, false, failure);
            case 3:
            case 8:
                return counted_bytes(source, column, 32, 2, 2, 4, 3, false, false, failure);
            case 4:
                return counted_bytes(source, column, 32, 2, 2, 1, 0, false, false, failure);
            default:
                return string_slots(source, column, 32, 2, 2, false, failure);
            }
        }

        /** @brief 03ae3d80：56B结构定义，32B成员的名字和两组16B原始散列记录。 */
        bool ddl_structure(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            return source.read_string(row, failure) &&
                counted_fields(source,
                    row,
                    16,
                    12,
                    4,
                    32,
                    7,
                    false,
                    true,
                    [&](std::uint64_t members, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(members + index * 32, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) &&
                counted_bytes(source, row, 24, 32, 4, 16, 7, false, true, failure) &&
                counted_bytes(source, row, 40, 48, 4, 16, 7, false, true, failure);
        }

        /** @brief 03ae3940：88B定义的私有数组；+48是下一定义的presence，不是alias。 */
        bool ddl_definition(SourceState &source, std::uint64_t definition, diagnostics::Failure &failure) {
            return source.read_string(definition + 8, failure) &&
                counted_fields(source,
                    definition,
                    32,
                    64,
                    4,
                    56,
                    7,
                    false,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.check_cancel(failure) || !ddl_structure(source, rows + index * 56, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) &&
                counted_fields(source,
                    definition,
                    40,
                    68,
                    2,
                    40,
                    7,
                    false,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 40;
                    if (!source.read_string(row, failure) ||
                        !counted_bytes(source, row, 8, 16, 4, 16, 7, false, true, failure) ||
                        !string_slots(source, row, 24, 32, 2, true, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure);
        }

        /** @brief 03ae4760：24B枚举的名字和按4B逻辑对齐读取的8B散列记录。 */
        bool dlog_enum(SourceState &source, std::uint64_t slot, diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 24, 7, false, [&](std::uint64_t header, diagnostics::Failure &failure) {
                return source.read_string(header, failure) &&
                    counted_bytes(source, header, 8, 16, 4, 8, 3, false, true, failure);
            }, failure);
        }

        /** @brief 03ae4330：32B列中的名字与可共享的24B枚举描述。 */
        bool dlog_columns(SourceState &source,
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
                false,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto column = rows + index * 32;
                    if (!source.read_string(column, failure) || !dlog_enum(source, column + 24, failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03ae52e0 / 03ae5230：8B槽数组中的私有24B序列化器，仅读取+8名字。 */
        bool dlog_serializers(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return counted_fields(source,
                header,
                pointer_offset,
                count_offset,
                4,
                8,
                7,
                false,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_fields(rows + index * 8,
                            1,
                            24,
                            7,
                            false,
                            [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return source.read_string(record + 8, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03ae4440：40B端点及16B参数行；不解释运行时端点函数指针。 */
        bool dlog_endpoint(SourceState &source, std::uint64_t slot, diagnostics::Failure &failure) {
            return source.read_fields(
                slot, 1, 40, 7, false, [&](std::uint64_t endpoint, diagnostics::Failure &failure) {
                return source.read_string(endpoint + 8, failure) &&
                    counted_fields(source,
                        endpoint,
                        16,
                        24,
                        4,
                        16,
                        7,
                        false,
                        true,
                        [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_string(rows + index * 16 + 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure);
            }, failure);
        }

        /** @brief 03ae3fb0 / 03ae4170：72B通道、前后序列化器数组和40B端点。 */
        bool dlog_channel(SourceState &source, std::uint64_t channel, diagnostics::Failure &failure) {
            return source.read_string(channel, failure) && dlog_serializers(source, channel, 8, 16, failure) &&
                dlog_serializers(source, channel, 24, 32, failure) && dlog_endpoint(source, channel + 40, failure);
        }

        /** @brief 03ae4870：136B事件中各有独立数量的行、列、散列表及通道引用。 */
        bool dlog_event(SourceState &source, std::uint64_t event, diagnostics::Failure &failure) {
            for (const auto offset : {0u, 8u, 16u}) {
                if (!source.read_string(event + offset, failure)) {
                    return false;
                }
            }
            if (!counted_fields(source,
                    event,
                    24,
                    32,
                    4,
                    56,
                    7,
                    false,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 56;
                    if (!source.read_string(row, failure) || !source.read_string(row + 8, failure) ||
                        !dlog_columns(source, row, 16, 24, failure) ||
                        !counted_bytes(source, row, 32, 40, 4, 8, 3, false, true, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !counted_bytes(source, event, 40, 48, 4, 8, 3, false, true, failure) ||
                !dlog_columns(source, event, 56, 64, failure) ||
                !counted_bytes(source, event, 72, 80, 4, 8, 3, false, true, failure)) {
                return false;
            }
            if (!counted_fields(source,
                    event,
                    88,
                    96,
                    4,
                    64,
                    7,
                    false,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 64;
                    if (!source.read_fields(row,
                            1,
                            72,
                            7,
                            false,
                            [&](std::uint64_t channel, diagnostics::Failure &failure) {
                        return dlog_channel(source, channel, failure);
                    },
                            failure) ||
                        !source.read_string(row + 8, failure)) {
                        return false;
                    }
                    for (const auto offset : {24u, 40u, 56u}) {
                        if (!source.read_string(row + offset, failure)) {
                            return false;
                        }
                    }
                }
                return true;
            },
                    failure)) {
                return false;
            }
            return source.read_string(event + 112, failure);
        }
    }

    bool read_string_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b11560 / 03b11690：列计数与原始索引表计数均为i32，不使用行列乘积。
        return counted_fields(source,
                   header,
                   24,
                   8,
                   4,
                   40,
                   7,
                   false,
                   true,
                   [&](std::uint64_t columns, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.check_cancel(failure) || !table_column(source, columns + index * 40, failure)) {
                    return false;
                }
            }
            return true;
        },
                   failure) &&
            counted_bytes(source, header, 32, 16, 4, 8, 7, false, true, failure);
    }

    bool read_ddl(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae3be0 / 03ae3940：迭代真实链表，避免把下一定义变成宿主递归栈。
        auto slot = header + 8;
        for (;;) {
            if (!source.check_cancel(failure)) {
                return false;
            }
            std::optional<std::uint64_t> definition;
            if (!source.read_array(slot, 1, 88, 7, true, definition, failure)) {
                return false;
            }
            if (!definition) {
                return true;
            }
            if (!ddl_definition(source, *definition, failure)) {
                return false;
            }
            slot = *definition + 48;
        }
    }

    bool read_sound_bank_list(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b0e170：u16数量的原始u64键；没有逐项的typed引用或CString读取。
        return counted_bytes(source, header, 8, 16, 2, 8, 7, false, false, failure);
    }

    bool read_dlog_schema(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03ae4ee0：常量表行的原始键已在父结构中；仅读取它们实际声明的字符串槽。
        if (!source.read_string(header + 8, failure) ||
            !counted_fields(source,
                header,
                16,
                24,
                4,
                40,
                7,
                false,
                true,
                [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = rows + index * 40;
                if (!source.read_string(row + 8, failure) ||
                    !counted_fields(source,
                        row,
                        16,
                        24,
                        4,
                        16,
                        7,
                        false,
                        true,
                        [&](std::uint64_t entries, std::size_t entry_count, diagnostics::Failure &failure) {
                    for (std::size_t entry = 0; entry < entry_count; ++entry) {
                        if (!source.read_string(entries + entry * 16 + 8, failure)) {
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
            !counted_fields(source,
                header,
                32,
                40,
                4,
                72,
                7,
                false,
                true,
                [&](std::uint64_t channels, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.check_cancel(failure) || !dlog_channel(source, channels + index * 72, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !counted_fields(source,
                header,
                72,
                80,
                4,
                136,
                7,
                false,
                true,
                [&](std::uint64_t events, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.check_cancel(failure) || !dlog_event(source, events + index * 136, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure)) {
            return false;
        }
        return counted_bytes(source, header, 88, 96, 4, 8, 3, false, true, failure);
    }
}
