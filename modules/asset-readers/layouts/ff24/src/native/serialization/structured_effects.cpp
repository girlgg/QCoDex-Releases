#include "structured_effects.hpp"
#include "source_state.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 借用唯一SourceState读取kind62私有结构；不拥有第二份流、共享或字段上下文。 */
        class EffectReader {
        public:
            explicit EffectReader(SourceState &source) : source(source) {}

            bool root(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t node_count;
                if (!count_i32(header + 8, header + 20, true, node_count, failure) ||
                    !source.read_fields(
                        header + 8, node_count, 192, 15, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < node_count; ++index) {
                        if (!node(rows + index * 192, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
                std::uint64_t script_count;
                if (!source.value(header + 58, 2, script_count, failure) ||
                    !array(header + 64, script_count, 4, 3, false, failure)) {
                    return false;
                }
                // 03bbd310仅核验已读4B脚本字符串索引，不读取或改写子载荷。
                return tail(header + 80, failure);
            }

        private:
            bool array(std::uint64_t slot,
                std::size_t count,
                std::size_t element_bytes,
                std::size_t alignment_mask,
                bool presence,
                diagnostics::Failure &failure) {
                std::optional<std::uint64_t> payload;
                return source.read_array(slot, count, element_bytes, alignment_mask, presence, payload, failure);
            }

            /** @brief i32数量只在实际内联分支读取；NULL与普通alias不解释未消费的计数。 */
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
                    failure = {"invalid_fastfile", "FF24 VFX has a negative serialized element count"};
                    return false;
                }
                count = static_cast<std::size_t>(raw_count);
                return true;
            }

            /** @brief 普通/shared/private的16B原始行数组；数量为相邻+8的i32。 */
            bool curves(std::uint64_t slot, diagnostics::Failure &failure) {
                std::size_t count;
                return count_i32(slot, slot + 8, false, count, failure) && array(slot, count, 16, 15, false, failure);
            }

            bool curve_group(
                std::uint64_t record, std::size_t first_offset, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!curves(record + first_offset + index * 16, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03afa620：16B上下文指向32B行；selector来自所属32B模块，不来自本行首字。 */
            bool context(std::uint64_t header, std::uint16_t selector, diagnostics::Failure &failure) {
                std::size_t count;
                if (!count_i32(header, header + 8, false, count, failure)) {
                    return false;
                }
                return source.read_fields(
                    header, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto row = rows + index * 32;
                        if (!source.check_cancel(failure)) {
                            return false;
                        }
                        switch (selector) {
                        case 14:
                            if (!source.read_asset(row, 11, failure)) {
                                return false;
                            }
                            break;
                        case 17:
                        case 33:
                            if (!source.read_asset(row, 9, failure)) {
                                return false;
                            }
                            break;
                        case 52:
                            if (!source.read_asset(row, 4, failure) || !source.read_asset(row + 8, 5, failure)) {
                                return false;
                            }
                            break;
                        case 20:
                            if (!source.read_asset(row, 79, failure)) {
                                return false;
                            }
                            break;
                        case 5:
                            for (std::size_t asset_index = 0; asset_index < 3; ++asset_index) {
                                if (!source.read_asset(row + asset_index * 8, 11, failure)) {
                                    return false;
                                }
                            }
                            break;
                        case 28:
                            if (!source.read_string(row, failure)) {
                                return false;
                            }
                            break;
                        case 37:
                            if (!source.read_asset(row, 78, failure)) {
                                return false;
                            }
                            break;
                        case 12:
                        case 13:
                            if (!source.read_asset(row, 53, failure)) {
                                return false;
                            }
                            break;
                        case 2:
                        case 26:
                        case 66:
                        case 67:
                        case 68:
                        case 69:
                        case 70:
                        case 71:
                        case 72:
                        case 73:
                            if (!source.read_asset(row, 62, failure)) {
                                return false;
                            }
                            break;
                        case 15:
                            if (!source.read_asset(row, 10, failure)) {
                                return false;
                            }
                            break;
                        default:
                            break;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03afc100实际选择的固定变体尺寸；39在03afcd5d指定160B并经03afc50b读取原始字节。 */
            static std::size_t module_bytes(std::uint16_t selector) {
                switch (selector) {
                case 3:
                case 6:
                case 16:
                case 22:
                case 23:
                case 27:
                case 38:
                case 49:
                    return 16;
                case 17:
                case 19:
                case 20:
                case 24:
                case 28:
                case 29:
                case 36:
                case 40:
                case 52:
                    return 32;
                case 0:
                case 5:
                case 11:
                case 18:
                case 21:
                case 37:
                case 43:
                case 44:
                case 46:
                case 48:
                case 50:
                case 53:
                case 55:
                case 57:
                case 60:
                case 61:
                case 63:
                case 64:
                    return 48;
                case 8:
                case 15:
                case 51:
                    return 64;
                case 65:
                    return 80;
                case 9:
                case 12:
                case 13:
                case 26:
                    return 96;
                case 25:
                case 54:
                case 56:
                case 67:
                case 68:
                    return 112;
                case 33:
                case 35:
                case 66:
                case 69:
                case 70:
                case 71:
                case 72:
                case 73:
                    return 128;
                case 1:
                case 7:
                case 42:
                case 47:
                case 59:
                case 62:
                    return 144;
                case 31:
                case 39:
                    return 160;
                case 32:
                case 34:
                case 41:
                case 45:
                    return 176;
                case 30:
                    return 192;
                case 58:
                    return 208;
                case 14:
                    return 272;
                case 2:
                    return 336;
                default:
                    return 0;
                }
            }

            /** @brief 模块8的64B变体在流3读取普通/shared/private字节区，无额外对齐。 */
            bool stream_payload(std::uint64_t record, diagnostics::Failure &failure) {
                if (!source.push_stream(3, failure)) {
                    return false;
                }
                std::uint64_t count;
                return source.value(record + 56, 4, count, failure) &&
                    array(record + 48, count, 1, 0, false, failure) && source.pop_stream(failure);
            }

            /** @brief 各变体的真实子字段顺序；无子字段的分支已由父读取其全部固定字节。 */
            bool module_fields(std::uint64_t record, std::uint16_t selector, diagnostics::Failure &failure) {
                switch (selector) {
                case 0:
                case 44:
                case 48:
                case 50:
                case 51:
                case 55:
                case 57:
                case 61:
                case 63:
                case 64:
                    return curve_group(record, 16, 2, failure);
                case 1:
                    return curve_group(record, 112, 2, failure);
                case 2:
                    return context(record + 8, selector, failure) && curves(record + 208, failure);
                case 5:
                case 14:
                case 17:
                case 20:
                case 28:
                case 52:
                    return context(record + 16, selector, failure);
                case 7:
                    return curve_group(record, 80, 4, failure);
                case 8:
                    return stream_payload(record, failure);
                case 12:
                case 13:
                    return context(record + 8, selector, failure);
                case 15:
                    return curve_group(record, 16, 2, failure) && context(record + 48, selector, failure);
                case 25:
                    return curve_group(record, 80, 2, failure);
                case 26:
                case 66:
                case 67:
                case 68:
                case 69:
                case 70:
                case 71:
                case 72:
                case 73:
                    return context(record + 80, selector, failure);
                case 29:
                    return curves(record + 16, failure);
                case 30:
                case 32:
                    return curve_group(record, 80, 6, failure);
                case 31:
                    return curve_group(record, 80, 5, failure);
                case 33: {
                    if (!context(record + 48, selector, failure)) {
                        return false;
                    }
                    std::uint64_t count;
                    return source.value(record + 72, 4, count, failure) &&
                        array(record + 64, count, 16, 3, false, failure) && curve_group(record, 80, 3, failure);
                }
                case 34:
                    return curve_group(record, 64, 7, failure);
                case 35:
                    return curve_group(record, 64, 4, failure);
                case 37:
                    return context(record + 32, selector, failure);
                case 41:
                case 42:
                    return curve_group(record, 16, 8, failure);
                case 45:
                    return curve_group(record, 16, 10, failure);
                case 47:
                    return curve_group(record, 48, 6, failure);
                case 54:
                case 56:
                case 59:
                case 62:
                    return curve_group(record, 16, 6, failure);
                case 58:
                    return curve_group(record, 16, 12, failure);
                case 65:
                    return curve_group(record, 16, 4, failure);
                default:
                    return true;
                }
            }

            bool module(std::uint64_t record, diagnostics::Failure &failure) {
                if (!source.check_cancel(failure)) {
                    return false;
                }
                std::uint64_t selector;
                if (!source.value(record + 18, 2, selector, failure)) {
                    return false;
                }
                const auto fixed_bytes = module_bytes(static_cast<std::uint16_t>(selector));
                if (fixed_bytes &&
                    !source.read_fields(
                        record, 1, fixed_bytes, 15, false, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                    return module_fields(variant, static_cast<std::uint16_t>(selector), failure);
                }, failure)) {
                    return false;
                }
                return source.read_counted_payload(record, 8, 16, 1, 4, 1, failure);
            }

            /** @brief 48B三单元对象的每个16B单元分别拥有i32数量的32B模块presence数组。 */
            bool module_groups(std::uint64_t triple, diagnostics::Failure &failure) {
                for (std::size_t group = 0; group < 3; ++group) {
                    const auto cell = triple + group * 16;
                    std::size_t count;
                    if (!count_i32(cell, cell + 8, true, count, failure) ||
                        !source.read_fields(
                            cell, count, 32, 15, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            if (!module(rows + index * 32, failure)) {
                                return false;
                            }
                        }
                        return true;
                    }, failure)) {
                        return false;
                    }
                }
                return true;
            }

            /** @brief 03afa370：192B节点先读取32B层数组及三单元模块，再读三个独立尾数组。 */
            bool node(std::uint64_t header, diagnostics::Failure &failure) {
                std::size_t level_count;
                if (!count_i32(header, header + 8, true, level_count, failure) ||
                    !source.read_fields(
                        header, level_count, 32, 15, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < level_count; ++index) {
                        if (!source.read_fields(rows + index * 32,
                                1,
                                48,
                                15,
                                true,
                                [&](std::uint64_t triple, diagnostics::Failure &failure) {
                            return module_groups(triple, failure);
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
                return curves(header + 80, failure) &&
                    source.read_counted_payload(header, 152, 151, 1, 4, 1, failure) &&
                    source.read_counted_payload(header, 160, 168, 4, 4, 3, failure, true);
            }

            /** @brief 03b0a1d0：24B记录仅selector1/2有子载荷；u64左移保留原生回绕。 */
            bool conditional_record(std::uint64_t record, diagnostics::Failure &failure) {
                std::uint64_t selector;
                if (!source.value(record + 16, 1, selector, failure)) {
                    return false;
                }
                if (selector != 1 && selector != 2) {
                    return true;
                }
                std::uint64_t count;
                return source.value(record + 8, 8, count, failure) &&
                    array(record, count << (selector == 1 ? 4 : 5), 1, 3, true, failure);
            }

            /** @brief 96B尾行的32B前缀；两个presence槽分别拥有CString槽数组和可空24B记录槽数组。 */
            bool tail_prefix(std::uint64_t record, diagnostics::Failure &failure) {
                if (!source.read_counted_payload(record, 0, 24, 2, 4, 3, failure)) {
                    return false;
                }
                std::uint64_t string_count;
                if (!source.value(record + 26, 2, string_count, failure) ||
                    !source.read_fields(record + 8,
                        string_count,
                        8,
                        7,
                        true,
                        [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < string_count; ++index) {
                        if (!source.check_cancel(failure) || !source.read_string(pointers + index * 8, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure)) {
                    return false;
                }
                std::uint64_t child_count;
                if (!source.value(record + 28, 2, child_count, failure)) {
                    return false;
                }
                return source.read_fields(
                    record + 16, child_count, 8, 7, true, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < child_count; ++index) {
                        if (!source.read_fields(pointers + index * 8,
                                1,
                                24,
                                7,
                                true,
                                [&](std::uint64_t child, diagnostics::Failure &failure) {
                            return conditional_record(child, failure);
                        },
                                failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03b0a280的88B单记录视图属于96B父行；其尾8B已由父数组原样读取。 */
            bool tail_record(std::uint64_t record, diagnostics::Failure &failure) {
                return tail_prefix(record, failure) && source.read_counted_payload(record, 32, 48, 2, 4, 3, failure) &&
                    source.read_counted_payload(record, 40, 50, 2, 2, 1, failure) &&
                    source.read_counted_payload(record, 64, 80, 1, 4, 1, failure) &&
                    source.read_counted_payload(record, 72, 81, 1, 4, 1, failure);
            }

            /** @brief 根+80内嵌48B尾记录，四个presence u16数组后读取96B行数组。 */
            bool tail(std::uint64_t header, diagnostics::Failure &failure) {
                if (!source.read_counted_payload(header, 0, 32, 1, 2, 1, failure) ||
                    !source.read_counted_payload(header, 8, 33, 1, 2, 1, failure) ||
                    !source.read_counted_payload(header, 16, 32, 1, 2, 1, failure) ||
                    !source.read_counted_payload(header, 24, 33, 1, 2, 1, failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!source.value(header + 36, 1, count, failure)) {
                    return false;
                }
                return source.read_fields(
                    header + 40, count, 96, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!tail_record(rows + index * 96, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            SourceState &source;
        };
    }

    bool read_effects(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        EffectReader reader(source);
        return reader.root(header, failure);
    }

    bool read_effect_table(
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
        case 199:
            // 03b01e30：两组各17个VFX槽，末槽递归引用本类型。
            return slots(header + 8, 17, 62, failure) && slots(header + 144, 17, 62, failure) &&
                source.read_asset(header + 288, 199, failure);
        case 205: {
            // 03adb700：56B子行的六个VFX槽从+8开始。
            std::uint64_t count;
            return slots(header + 8, 6, 62, failure) && source.value(header + 56, 4, count, failure) &&
                source.read_fields(
                    header + 64, count, 56, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!slots(rows + index * 56 + 8, 6, 62, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
        case 214:
            // 03b13970：136B固定头内的16个VFX槽。
            return slots(header + 8, 16, 62, failure);
        case 233:
            // 03af1170：64+23组，每组四个相邻VFX槽，均已包含在2800B根头。
            return slots(header + 16, (64 + 23) * 4, 62, failure);
        case 234:
            // 03af15a0：CString槽和typed233表分别检查presence；尾字节在逻辑流11。
            if (!table_fields::counted_fields(source,
                    header,
                    16,
                    8,
                    4,
                    8,
                    7,
                    true,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_string(rows + index * 8, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 24, 8, 4, 4, 3, failure, true) ||
                !table_fields::counted_fields(source,
                    header,
                    168,
                    8,
                    4,
                    8,
                    7,
                    true,
                    true,
                    [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
                return slots(rows, count, 233, failure);
            },
                    failure)) {
                return false;
            }
            return source.push_stream(11, failure) &&
                source.read_counted_payload(header, 176, 184, 4, 1, 3, failure, true) && source.pop_stream(failure);
        default:
            failure = {"invalid_fastfile", "FF24 effect table reader received an unrelated asset kind"};
            return false;
        }
    }
}
