#include "structured_sound.hpp"
#include "source_state.hpp"
#include "structured_scripts.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 03b0d880：32B子行中的CString、presence CString槽表和独立qword数组。 */
        bool name_value_rows(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.read_string(row, failure) || !source.value(row + 8, 4, count, failure) ||
                !source.read_fields(
                    row + 16, count, 8, 7, true, [&](std::uint64_t slots, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(slots + index * 8, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return source.read_counted_payload(row, 24, 8, 4, 8, 7, failure);
        }

        /** @brief 03b0d990 / 03b0db60：两种64B表行具有相同的文件读取字段，不解释其声音业务键。 */
        bool name_table_row(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            if (!source.read_string(row + 8, failure) || !source.read_string(row + 16, failure) ||
                !source.read_string(row + 24, failure)) {
                return false;
            }
            std::uint64_t count;
            if (!source.value(row + 32, 4, count, failure) ||
                !source.read_fields(
                    row + 40, count, 32, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!name_value_rows(source, rows + index * 32, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return source.read_counted_payload(row, 48, 32, 4, 8, 7, failure) &&
                source.read_counted_payload(row, 56, 32, 4, 4, 3, failure);
        }

        bool typed_rows(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t row_size,
            std::size_t asset_offset,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            return source.read_fields(
                slot, count, row_size, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * row_size + asset_offset, kind, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
        /** @brief 03b0e930：232B私有声音表；80B行只额外读取+32 CString。 */
        bool sound_table(SourceState &source, std::uint64_t header, bool standalone, diagnostics::Failure &failure) {
            std::uint64_t first_count;
            std::optional<std::uint64_t> payload;
            if (!source.value(header + 16, 4, first_count, failure) ||
                !source.read_array(header + 8, first_count, 32, 7, !standalone, payload, failure) ||
                !source.read_counted_payload(header, 24, 32, 4, 32, 7, failure) ||
                !source.read_counted_payload(header, 40, 48, 4, 16, 7, failure) ||
                !source.read_counted_payload(header, 56, 64, 4, 24, 7, failure) ||
                !source.read_counted_payload(header, 72, 80, 4, 32, 7, failure)) {
                return false;
            }
            if (!standalone && !source.read_counted_payload(header, 88, 96, 4, 24, 7, failure)) {
                return false;
            }
            for (const auto offset : {88u, 104u, 136u}) {
                if (offset == 88 && !standalone) {
                    continue;
                }
                if (standalone && offset == 136) {
                    break;
                }
                std::uint64_t count;
                if (!source.value(header + offset + 8, 4, count, failure) ||
                    !source.read_fields(
                        header + offset, count, 80, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_string(rows + index * 80 + 32, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
                if (offset == 104 && !source.read_counted_payload(header, 120, 128, 4, 64, 7, failure)) {
                    return false;
                }
            }
            if (standalone) {
                return source.read_counted_payload(header, 136, 144, 4, 32, 7, failure) &&
                    source.read_counted_payload(header, 152, 160, 4, 24, 7, failure) &&
                    source.read_counted_payload(header, 168, 176, 4, 232, 7, failure) &&
                    source.read_counted_payload(header, 184, 192, 4, 24, 7, failure) &&
                    source.read_counted_payload(header, 200, 208, 4, 32, 7, failure) &&
                    source.read_counted_payload(header, 216, 224, 4, 24, 7, failure);
            }
            return source.read_counted_payload(header, 152, 160, 4, 32, 7, failure) &&
                source.read_counted_payload(header, 168, 176, 4, 24, 7, failure) &&
                source.read_counted_payload(header, 184, 192, 4, 232, 7, failure) &&
                source.read_counted_payload(header, 200, 208, 4, 24, 7, failure) &&
                source.read_counted_payload(header, 216, 224, 4, 32, 7, failure);
        }

        /** @brief 03b0af40：48B行的64B子行及240B私有引用组。 */
        bool bank_alias(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.value(header + 24, 2, count, failure)) {
                return false;
            }
            return source.read_fields(
                header, count, 64, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 64;
                    if (!source.read_fields(row + 8,
                            1,
                            240,
                            7,
                            false,
                            [&](std::uint64_t record, diagnostics::Failure &failure) {
                        return source.read_asset(record + 8, 217, failure) &&
                            source.read_asset(record + 24, 162, failure);
                    },
                            failure) ||
                        !source.read_asset(row + 48, 193, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03b0d720：24B区域行的96B子行及四个presence载荷。 */
        bool bank_zone(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.value(header + 16, 4, count, failure)) {
                return false;
            }
            return source.read_fields(
                header + 8, count, 96, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 96;
                    if (!source.read_counted_payload(row, 8, 60, 1, 120, 7, failure) ||
                        !source.read_counted_payload(row, 16, 61, 1, 120, 7, failure) ||
                        !source.read_counted_payload(row, 24, 62, 1, 120, 7, failure) ||
                        !source.read_counted_payload(row, 32, 61, 1, 1, 0, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03ae6800：72B设备组按自身数量和根数量读取私有数组。 */
        bool equipment_group(
            SourceState &source, std::uint64_t group, std::uint64_t root, diagnostics::Failure &failure) {
            std::uint64_t count, root_count;
            if (!source.value(group, 4, count, failure) || !source.value(root + 8, 4, root_count, failure) ||
                !source.read_fields(group + 8,
                    count,
                    24,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 24;
                    if (!source.read_string(row, failure) || !source.read_asset(row + 8, 39, failure) ||
                        !source.read_asset(row + 16, 39, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_fields(
                    group + 16, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                std::optional<std::uint64_t> payload;
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 16;
                    if (!source.read_array(row, root_count, 24, 7, true, payload, failure) ||
                        !source.read_array(row + 8, root_count, 24, 7, true, payload, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return source.read_counted_payload(group, 24, 0, 4, 2088, 7, failure) &&
                source.read_counted_payload(group, 32, 0, 4, 480, 7, failure) &&
                source.read_counted_payload(group, 40, 0, 4, 48384, 7, failure) &&
                source.read_counted_payload(group, 48, 0, 4, 48384, 7, failure) &&
                source.read_counted_payload(group, 56, 0, 4, 48384, 7, failure) &&
                source.read_counted_payload(group, 64, 0, 4, 48, 7, failure);
        }

        /** @brief 03ae6480：520B equipment根与5个72B组；未知原始行不解释为游戏声音语义。 */
        bool equipment_sound(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_fields(
                    header + 24, 5, 72, 7, true, [&](std::uint64_t groups, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < 5; ++index) {
                    if (!equipment_group(source, groups + index * 72, header, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            std::uint64_t count, root_count;
            if (!source.value(header + 32, 4, count, failure) ||
                !source.read_fields(
                    header + 40, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(rows + index * 16, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            for (std::size_t group = 0; group < 3; ++group) {
                const auto slot = header + 48 + group * 8;
                std::uint64_t present;
                if (!source.value(slot, 8, present, failure)) {
                    return false;
                }
                if (!present) {
                    continue;
                }
                std::uint64_t group_header, group_count;
                if (!source.value(header + 24, 8, group_header, failure) ||
                    !source.value(group_header, 4, group_count, failure) ||
                    !source.read_fields(
                        slot, group_count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    std::optional<std::uint64_t> payload;
                    for (std::size_t index = 0; index < group_count; ++index) {
                        if (!source.read_array(rows + index * 16 + 8, count, 112, 3, true, payload, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
            }
            if (!source.value(header + 8, 4, root_count, failure) ||
                !source.read_fields(
                    header + 72, count, 8, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                std::optional<std::uint64_t> payload;
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_array(rows + index * 8, root_count, 24, 7, true, payload, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return source.read_counted_payload(header, 80, 8, 4, 24, 7, failure);
        }

        /** @brief 03b0ad20：280B私有数据描述符的文件块、打包字段和五个内嵌分布。 */
        bool bank_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.read_string(header + 8, failure) || !source.value(header + 24, 4, count, failure) ||
                !source.read_fields(header + 32,
                    count,
                    80,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 80;
                    std::uint64_t present, child_count;
                    if (!source.read_counted_payload(row, 8, 0, 4, 1, 0, failure, true) ||
                        !source.value(row + 32, 8, present, failure) ||
                        !source.value(row + 16, 4, child_count, failure)) {
                        return false;
                    }
                    if (present && (child_count & 0x80000000u)) {
                        failure = {"invalid_fastfile", "FF24 sound bank has a negative block count"};
                        return false;
                    }
                    if (!source.read_fields(row + 32,
                            child_count,
                            64,
                            15,
                            true,
                            [&](std::uint64_t children, diagnostics::Failure &failure) {
                        for (std::size_t child = 0; child < child_count; ++child) {
                            if (!source.read_counted_payload(children + child * 64, 48, 32, 4, 1, 0, failure, true)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure) ||
                        !source.read_counted_payload(row, 40, 48, 4, 1, 0, failure, true)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_packed_data(header + 40, failure)) {
                return false;
            }
            for (const auto offset : {88u, 128u, 160u, 200u, 216u}) {
                if (!source.read_distribution(header + offset, failure)) {
                    return false;
                }
            }
            return true;
        }
    }

    bool read_sound_globals(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 22: // 03b0ce80
            return source.read_counted_payload(header, 16, 8, 4, 16, 7, failure);
        case 23: // 03b0c000
            return source.read_counted_payload(header, 8, 0, 4, 16, 7, failure);
        case 24: // 03b0bae0
            return source.read_counted_payload(header, 0, 16, 4, 16, 7, failure) &&
                source.read_counted_payload(header, 8, 20, 4, 16, 7, failure);
        case 25: // 03b0d020
            return source.read_counted_payload(header, 0, 8, 4, 72, 7, failure);
        case 26: // 03b0b950
            return source.read_counted_payload(header, 0, 8, 4, 32, 7, failure);
        case 27: // 03b0c690
            return source.read_counted_payload(header, 0, 8, 4, 16, 7, failure);
        case 28: // 03b0c4f0
            return source.read_counted_payload(header, 0, 8, 4, 96, 7, failure);
        case 29:
            return true;
        case 30: { // 03b0bca0：8B行是typed227槽。
            std::uint64_t count;
            return source.value(header + 8, 4, count, failure) && typed_rows(source, header, count, 8, 0, 227, failure);
        }
        case 31: // 03b0be60
            return source.read_counted_payload(header, 0, 8, 4, 24, 7, failure);
        case 32: // 03b0c9e0
            return source.read_counted_payload(header, 0, 8, 4, 64, 7, failure);
        case 33: // 03b0c1a0
            return source.read_counted_payload(header, 8, 0, 4, 88, 7, failure);
        case 34: { // 03b0c820：每184B行+16为typed39槽。
            std::uint64_t count;
            return source.value(header + 8, 4, count, failure) &&
                typed_rows(source, header, count, 184, 16, 39, failure);
        }
        case 35:
        case 36: { // 03b0c330 / 03b0cb70
            std::uint64_t count;
            if (!source.value(header, 4, count, failure) ||
                !source.read_fields(
                    header + 8, count, 64, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!name_table_row(source, rows + index * 64, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return source.read_counted_payload(header, 16, 0, 4, 8, 7, failure);
        }
        default:
            failure = {"invalid_fastfile", "FF24 sound global reader received an unrelated asset kind"};
            return false;
        }
    }

    bool read_sound_modifier(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b0d410 / 03b0d310：112B presence子记录，首数组递归引用kind162。
        return source.read_distribution(header + 16, failure) &&
            source.read_fields(header + 72, 1, 112, 7, true, [&](std::uint64_t record, diagnostics::Failure &failure) {
            std::uint64_t count;
            if (!source.value(record + 8, 4, count, failure) ||
                !typed_rows(source, record, count, 8, 0, 162, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < 6; ++index) {
                const auto offset = 16 + index * 16;
                if (!source.read_counted_payload(record, offset, offset + 8, 4, 4, 3, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool read_sound_table(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return sound_table(source, header, true, failure);
    }

    bool read_sound_config(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        const auto slots =
            [&](std::uint64_t first, std::size_t count, std::uint32_t asset_kind, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_asset(first + index * 8, asset_kind, failure)) {
                    return false;
                }
            }
            return true;
        };
        switch (kind) {
        case 195:
            // 03adead0：32B行+24 typed21，根+48已有32B脚本对象。
            return table_fields::counted_fields(source,
                       header,
                       40,
                       36,
                       4,
                       32,
                       7,
                       true,
                       true,
                       [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * 32 + 24, 21, failure)) {
                        return false;
                    }
                }
                return true;
            },
                       failure) &&
                read_script_object(source, header + 48, failure);
        case 198:
            // 03b016d0：presence的原始16B记录，数量i32。
            return source.read_counted_payload(header, 16, 24, 4, 16, 7, failure, true);
        case 201:
            // 03ae72b0/03ae71d0：四个presence的24B组，每组的三个presence均含15个typed200槽。
            for (std::size_t group = 0; group < 4; ++group) {
                if (!source.read_fields(header + 8 + group * 8,
                        1,
                        24,
                        7,
                        true,
                        [&](std::uint64_t record, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < 3; ++index) {
                        if (!source.read_fields(record + index * 8,
                                15,
                                8,
                                7,
                                true,
                                [&](std::uint64_t rows, diagnostics::Failure &failure) {
                            return slots(rows, 15, 200, failure);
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
        case 203:
            // 03ae6cb0：三个内嵌typed200槽。
            return slots(header + 8, 3, 200, failure);
        case 204:
            // 03af13c0：六组各四槽，与连续24槽的原读取顺序一致。
            return slots(header + 8, 24, 200, failure);
        case 207:
            // 03aefef0：六个内嵌typed200槽。
            return slots(header + 8, 6, 200, failure);
        case 209:
            return equipment_sound(source, header, failure);
        case 210: {
            // 03b0e610：六个独立640B块按32B对齐，三个160B块无额外对齐。
            if (!source.read_counted_payload(header, 16, 8, 4, 8, 7, failure)) {
                return false;
            }
            std::optional<std::uint64_t> payload;
            for (std::size_t index = 0; index < 6; ++index) {
                if (!source.read_array(header + 104 + index * 8, 1, 640, 31, true, payload, failure)) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < 3; ++index) {
                if (!source.read_array(header + 152 + index * 8, 1, 160, 0, true, payload, failure)) {
                    return false;
                }
            }
            return true;
        }
        case 218:
            // 03b02490：typed39在固定头+24。
            return source.read_asset(header + 24, 39, failure);
        case 238:
            // 03b01440/03b01880：两个16槽数组，逐项typed198，不能当CString读取。
            return slots(header + 8, 32, 198, failure);
        default:
            failure = {"invalid_fastfile", "FF24 sound configuration reader received an unrelated asset kind"};
            return false;
        }
    }

    bool read_sound_curve(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_distribution(header + 16, failure);
    }

    bool read_sound_bank(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        // 03b0b220：kind37/39共用368B文件布局，不创建运行时声音对象。
        std::uint64_t aliases, zones, strings, assets;
        if (!source.value(header + 32, 4, aliases, failure) ||
            !source.read_fields(header + 40,
                aliases,
                48,
                7,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < aliases; ++index) {
                if (!bank_alias(source, rows + index * 48, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !source.read_counted_payload(header, 48, 32, 4, 4, 1, failure) ||
            !sound_table(source, header + 56, false, failure) || !source.value(header + 288, 4, zones, failure) ||
            !source.read_fields(header + 296,
                zones,
                24,
                7,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < zones; ++index) {
                if (!bank_zone(source, rows + index * 24, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !source.value(header + 304, 4, strings, failure) ||
            !source.read_fields(header + 312,
                strings,
                144,
                7,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < strings; ++index) {
                if (!source.read_string(rows + index * 144 + 8, failure) ||
                    !source.read_string(rows + index * 144 + 24, failure)) {
                    return false;
                }
            }
            return true;
        },
                failure) ||
            !source.value(header + 320, 4, assets, failure) ||
            !typed_rows(source, header + 328, assets, 8, 0, 193, failure)) {
            return false;
        }
        return source.read_fields(
            header + 344, 1, 280, 7, false, [&](std::uint64_t record, diagnostics::Failure &failure) {
            return bank_data(source, record, failure);
        }, failure);
    }
}
