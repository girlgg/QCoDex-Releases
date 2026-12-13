#include "structured_sound.hpp"
#include "source_state.hpp"
#include "../sound_table_layouts.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 03b0d880：按声明消费音效名称、字符串槽表和独立键表。 */
        bool name_value_rows(
            SourceState &source, std::uint64_t row, const SoundTableLayouts &layouts, diagnostics::Failure &failure) {
            const auto &record = layouts.name_value;
            const auto alignment = layouts.name_array_alignment - 1;
            for (const auto index : record.read_order) {
                const auto field = sound_value_children[index];
                const auto slot = record.at(field);
                if (index == 0) {
                    if (!source.read_string(row + slot, failure)) {
                        return false;
                    }
                } else if (index == 1) {
                    std::uint64_t count;
                    const auto &pointer = layouts.name_pointer;
                    if (!source.value(row + record.count_at(field), 4, count, failure) ||
                        !source.read_fields(row + slot,
                            count,
                            pointer.size,
                            alignment,
                            true,
                            [&](std::uint64_t array, diagnostics::Failure &issue) {
                        for (std::size_t i = 0; i < count; ++i) {
                            if (!source.read_string(array + i * pointer.size + pointer.at("string"), issue)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                } else if (!source.read_counted_payload(
                               row, slot, record.count_at(field), 4, layouts.name_key.size, alignment, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03b0d990／03b0db60 共用名称行，子体次序与字段坐标来自同一结构。 */
        bool name_table_row(
            SourceState &source, std::uint64_t row, const SoundTableLayouts &layouts, diagnostics::Failure &failure) {
            const auto &record = layouts.name_row;
            const auto alignment = layouts.name_array_alignment - 1;
            for (const auto index : record.read_order) {
                const auto field = sound_name_children[index];
                const auto slot = record.at(field);
                if (index < 3) {
                    if (!source.read_string(row + slot, failure)) {
                        return false;
                    }
                } else if (index == 3) {
                    std::uint64_t count;
                    if (!source.value(row + record.count_at(field), 4, count, failure) ||
                        !source.read_fields(row + slot,
                            count,
                            layouts.name_value.size,
                            alignment,
                            true,
                            [&](std::uint64_t array, diagnostics::Failure &issue) {
                        for (std::size_t i = 0; i < count; ++i) {
                            if (!name_value_rows(source, array + i * layouts.name_value.size, layouts, issue)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                } else {
                    const auto &element = index == 4 ? layouts.name_key : layouts.name_index;
                    const auto mask = index == 4 ? alignment : layouts.name_index_alignment - 1;
                    if (!source.read_counted_payload(
                            row, slot, record.count_at(field), 4, element.size, mask, failure)) {
                        return false;
                    }
                }
            }
            return true;
        }

        bool typed_rows(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t row_size,
            std::size_t asset_offset,
            std::uint32_t kind,
            diagnostics::Failure &failure,
            std::size_t alignment = 7) {
            return source.read_fields(
                slot, count, row_size, alignment, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(rows + index * row_size + asset_offset, kind, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
        /** @brief 03b0e930：232B私有声音表；80B行只额外读取+32 CString。 */

        /** @brief 03b0af40：48B行的64B子行及240B私有引用组。 */

        /** @brief 03b0d720：24B区域行的96B子行及四个presence载荷。 */

        /** @brief 03ae6800：72B设备组按自身数量和根数量读取私有数组。 */

        /** @brief 03ae6480：520B equipment根与5个72B组；未知原始行不解释为游戏声音语义。 */

        /** @brief 03b0ad20：280B私有数据描述符的文件块、打包字段和五个内嵌分布。 */
    }

    bool read_sound_globals(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.sound_table_layouts();
        const auto *global = layouts.global(kind);
        if (!global) {
            failure = {"invalid_fastfile", "FF24 sound global reader received an unrelated asset kind"};
            return false;
        }
        for (const auto index : global->root.read_order) {
            const auto &array = global->arrays[index];
            const auto slot = global->root.at(array.field);
            const auto count_offset = global->root.count_at(array.field);
            const auto alignment = array.alignment - 1;
            if (array.target_kind || array.read_names) {
                std::uint64_t count;
                if (!source.value(header + count_offset, 4, count, failure)) {
                    return false;
                }
                if (array.target_kind) {
                    if (!typed_rows(source,
                            header + slot,
                            count,
                            array.row->size,
                            array.asset_offset,
                            *array.target_kind,
                            failure,
                            alignment)) {
                        return false;
                    }
                } else if (!source.read_fields(header + slot,
                               count,
                               array.row->size,
                               alignment,
                               true,
                               [&](std::uint64_t rows, diagnostics::Failure &issue) {
                    for (std::size_t n = 0; n < count; ++n) {
                        if (!name_table_row(source, rows + n * array.row->size, layouts, issue)) {
                            return false;
                        }
                    }
                    return true;
                },
                               failure)) {
                    return false;
                }
            } else if (!source.read_counted_payload(
                           header, slot, count_offset, 4, array.row->size, alignment, failure)) {
                return false;
            }
        }
        return true;
    }

}
