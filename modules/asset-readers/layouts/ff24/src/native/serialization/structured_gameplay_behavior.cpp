#include "structured_gameplay_behavior.hpp"
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief 空槽及普通alias不消费数量；只有需要新内联载荷时解释有符号i32。 */
        bool field_count(SourceState &source,
            std::uint64_t slot,
            std::uint64_t count_at,
            bool presence,
            std::size_t &count,
            diagnostics::Failure &failure) {
            std::uint64_t pointer, raw_count;
            if (!source.value(slot, 8, pointer, failure)) {
                return false;
            }
            if (!pointer || (!presence && pointer != shared_inline && pointer != private_inline)) {
                count = 0;
                return true;
            }
            if (!source.value(count_at, 4, raw_count, failure)) {
                return false;
            }
            const auto signed_count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
            if (signed_count < 0) {
                failure = {"invalid_fastfile", "FF24 behavior array has a negative row count"};
                return false;
            }
            count = static_cast<std::size_t>(signed_count);
            return true;
        }

        /** @brief 03adef00/03adefc0/03adf0a0中16B条件行只含固定脚本索引，没有外部字段。 */
        bool conditions(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            diagnostics::Failure &failure) {
            return source.read_counted_payload(header, pointer_offset, count_offset, 4, 16, 3, failure, true);
        }

        bool sequence_row(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            if (!source.read_counted_payload(row, 8, 4, 4, 4, 3, failure, true) ||
                !source.read_counted_payload(row, 24, 16, 4, 4, 3, failure, true)) {
                return false;
            }
            std::uint64_t selector;
            if (!source.value(row + 168, 1, selector, failure)) {
                return false;
            }
            const auto record = row + 32;
            if (selector == 1) {
                for (std::size_t index = 0; index < 8; ++index) {
                    if (!conditions(source, record, 16 + index * 16, 12 + index * 16, failure)) {
                        return false;
                    }
                }
            } else if (selector == 2) {
                return conditions(source, record, 8, 16, failure) && conditions(source, record, 40, 48, failure);
            }
            return true;
        }

        bool sequence(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_counted_payload(header, 16, 24, 4, 24, 3, failure, true) ||
                !source.read_counted_payload(header, 32, 28, 4, 8, 3, failure, true)) {
                return false;
            }
            std::size_t count;
            if (!field_count(source, header + 48, header + 40, true, count, failure) ||
                !source.read_fields(header + 48,
                    count,
                    200,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!sequence_row(source, rows + index * 200, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 64, 56, 4, 88, 3, failure, true) ||
                !source.read_counted_payload(header, 80, 72, 4, 24, 3, failure, true) ||
                !field_count(source, header + 96, header + 88, true, count, failure)) {
                return false;
            }
            return source.read_fields(
                header + 96, count, 24, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 24;
                    std::uint64_t selector;
                    if (!source.check_cancel(failure) || !source.value(row + 16, 1, selector, failure) ||
                        (selector == 9 && !conditions(source, row, 8, 4, failure))) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03ada890：32B参数描述符的ordinary/sentinel数组，12B行内索引不另取BODY。 */
        bool asm_parameters(SourceState &source, std::uint64_t descriptor, diagnostics::Failure &failure) {
            std::size_t count;
            std::optional<std::uint64_t> data;
            return field_count(source, descriptor + 8, descriptor + 4, false, count, failure) &&
                source.read_array(descriptor + 8, count, 12, 3, false, data, failure);
        }

        /** @brief 03adae00：state尾union按根mode选择16B固定块或32B带presence参数块。 */
        bool asm_state_variant(
            SourceState &source, std::uint64_t slot, std::uint64_t mode, diagnostics::Failure &failure) {
            std::optional<std::uint64_t> data;
            if (mode == 0) {
                return source.read_array(slot, 1, 16, 3, true, data, failure);
            }
            if (mode != 1) {
                return true;
            }
            return source.read_fields(
                slot, 1, 32, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                return source.read_counted_payload(descriptor, 8, 4, 4, 12, 3, failure, true);
            }, failure);
        }

        /** @brief 03adaa90：312B状态行的transition、参数组、原始索引及根mode控制的尾载荷。 */
        bool asm_state(SourceState &source, std::uint64_t row, std::uint64_t mode, diagnostics::Failure &failure) {
            std::size_t count;
            if (!field_count(source, row, row + 8, true, count, failure) ||
                !source.read_fields(row,
                    count,
                    48,
                    7,
                    true,
                    [&](std::uint64_t transitions, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!asm_parameters(source, transitions + index * 48 + 8, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(row, 40, 48, 4, 4, 3, failure, true)) {
                return false;
            }
            for (std::size_t index = 0; index < 5; ++index) {
                if (!asm_parameters(source, row + 56 + index * 32, failure)) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < 5; ++index) {
                if (!source.read_counted_payload(row, 232 + index * 16, 228 + index * 16, 4, 12, 3, failure, true)) {
                    return false;
                }
            }
            return asm_state_variant(source, row + 304, mode, failure);
        }

        bool animation_state_machine(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t mode;
            std::size_t count;
            if (!source.value(header + 76, 4, mode, failure) ||
                !field_count(source, header + 16, header + 24, true, count, failure) ||
                !source.read_fields(header + 16,
                    count,
                    312,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!asm_state(source, rows + index * 312, mode, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !field_count(source, header + 32, header + 40, true, count, failure) ||
                !source.read_fields(header + 32,
                    count,
                    72,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 72;
                    if (!asm_parameters(source, row + 8, failure) || !asm_parameters(source, row + 40, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 48, 56, 4, 16, 7, failure, true) ||
                !source.read_counted_payload(header, 64, 56, 4, 4, 3, failure, true)) {
                return false;
            }
            std::optional<std::uint64_t> data;
            if (mode == 1) {
                return source.read_array(header + 88, 1, 1, 0, true, data, failure);
            }
            if (mode != 0) {
                return true;
            }
            return source.read_fields(
                header + 88, 1, 16, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                return source.read_counted_payload(descriptor, 0, 8, 4, 4, 3, failure, true);
            }, failure);
        }

        bool raw_field(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            std::size_t count_width,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::uint64_t count;
            std::optional<std::uint64_t> data;
            return source.value(header + count_offset, count_width, count, failure) &&
                source.read_array(
                    header + pointer_offset, count, element_bytes, alignment_mask, presence, data, failure);
        }

        /** @brief kind100共享根mode的状态/alias结构；只解释内嵌原生字段，不执行动画状态。 */
        class AnimSetReader {
        public:
            explicit AnimSetReader(SourceState &source) : source(source) {}

            bool read(std::uint64_t header, diagnostics::Failure &failure) {
                std::uint64_t count;
                if (!source.value(header + 48, 4, mode, failure) || !source.value(header + 40, 4, count, failure) ||
                    !source.read_fields(
                        header + 32, count, 120, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!state(rows + index * 120, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure)) {
                    return false;
                }
                if (mode == 0) {
                    return source.read_fields(
                        header + 96, 1, 192, 7, true, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                        std::uint64_t animation_count;
                        return source.read_counted_payload(variant, 152, 160, 4, 8, 3, failure, true) &&
                            source.value(variant + 168, 4, animation_count, failure) &&
                            source.read_fields(variant + 176,
                                animation_count,
                                8,
                                7,
                                false,
                                [&](std::uint64_t slots, diagnostics::Failure &failure) {
                            return animations(slots, animation_count, failure);
                        },
                                failure);
                    }, failure);
                }
                if (mode == 1) {
                    return source.read_fields(
                        header + 96, 1, 112, 7, true, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                        return player_variant(variant, failure);
                    }, failure);
                }
                return true;
            }

        private:
            bool animations(std::uint64_t slots, std::size_t count, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(slots + index * 8, 7, failure)) {
                        return false;
                    }
                }
                return true;
            }

            bool parameter_rows(std::uint64_t slot, std::size_t count, diagnostics::Failure &failure) {
                return source.read_fields(
                    slot, count, 32, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!asm_parameters(source, rows + index * 32, failure)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            /** @brief 03add870：48B AI alias或144B player alias，由根mode选择presence正文。 */
            bool alias_variant(std::uint64_t slot, diagnostics::Failure &failure) {
                if (mode == 0) {
                    return source.read_fields(
                        slot, 1, 48, 7, true, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                        return source.read_counted_payload(variant, 32, 40, 4, 12, 3, failure);
                    }, failure);
                }
                if (mode == 1) {
                    return source.read_fields(
                        slot, 1, 144, 7, true, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                        return source.read_counted_payload(variant, 72, 80, 4, 32, 3, failure) &&
                            source.read_counted_payload(variant, 96, 104, 4, 4, 3, failure);
                    }, failure);
                }
                return true;
            }

            /** @brief 03add650：104B alias行内的40B原始记录、参数、索引与mode载荷。 */
            bool alias(std::uint64_t row, diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.check_cancel(failure) && source.read_counted_payload(row, 8, 16, 4, 40, 7, failure) &&
                    source.value(row + 32, 4, count, failure) && parameter_rows(row + 24, count, failure) &&
                    raw_field(source, row, 40, 48, 4, 4, 3, false, failure) &&
                    raw_field(source, row, 72, 80, 4, 16, 3, false, failure) && alias_variant(row + 96, failure);
            }

            /** @brief 03ad9890/03b00390的嵌套16B表，只有player中间一层使用ordinary引用。 */
            bool state_variant(std::uint64_t slot, diagnostics::Failure &failure) {
                if (mode != 0 && mode != 1) {
                    return true;
                }
                return source.read_fields(
                    slot, 1, mode == 0 ? 16 : 48, 7, true, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                    std::uint64_t count;
                    const auto pointer_offset = mode == 0 ? 0u : 40u;
                    const auto count_offset = mode == 0 ? 8u : 37u;
                    return source.value(variant + count_offset, 1, count, failure) &&
                        source.read_fields(variant + pointer_offset,
                            count,
                            16,
                            7,
                            true,
                            [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            const auto row = rows + index * 16;
                            std::uint64_t child_count;
                            if (!source.value(row + 8, 2, child_count, failure) ||
                                !source.read_fields(row,
                                    child_count,
                                    16,
                                    7,
                                    mode == 0,
                                    [&](std::uint64_t children, diagnostics::Failure &failure) {
                                for (std::size_t child_index = 0; child_index < child_count; ++child_index) {
                                    if (!source.read_counted_payload(
                                            children + child_index * 16, 0, 8, 4, 4, 3, failure)) {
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
                }, failure);
            }

            /** @brief 03adcab0：32B打包描述符及presence的32B、16B、12B原始记录。 */
            bool packed_state(std::uint64_t descriptor, diagnostics::Failure &failure) {
                std::uint64_t count;
                return source.read_counted_payload(descriptor, 0, 8, 2, 32, 7, failure) &&
                    source.value(descriptor + 24, 2, count, failure) &&
                    source.read_fields(
                        descriptor + 16, count, 16, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!source.read_counted_payload(rows + index * 16, 0, 8, 4, 12, 3, failure, true)) {
                            return false;
                        }
                    }
                    return true;
                }, failure);
            }

            bool state(std::uint64_t row, diagnostics::Failure &failure) {
                std::uint64_t alias_count, entry_count;
                if (!source.value(row + 16, 4, alias_count, failure) ||
                    !source.read_fields(row + 8,
                        alias_count,
                        104,
                        7,
                        false,
                        [&](std::uint64_t aliases, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < alias_count; ++index) {
                        if (!alias(aliases + index * 104, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !source.value(row + 32, 4, entry_count, failure) ||
                    !source.read_fields(row + 24,
                        entry_count,
                        56,
                        7,
                        true,
                        [&](std::uint64_t entries, diagnostics::Failure &failure) {
                    for (std::size_t index = 0; index < entry_count; ++index) {
                        const auto entry = entries + index * 56;
                        std::uint64_t parameter_count;
                        if (!source.value(entry + 24, 4, parameter_count, failure) ||
                            !parameter_rows(entry + 16, parameter_count, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure) ||
                    !raw_field(source, row, 48, 44, 4, 4, 1, false, failure) ||
                    !source.read_fields(
                        row + 56, 1, 32, 7, true, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                    return packed_state(descriptor, failure);
                }, failure)) {
                    return false;
                }
                return state_variant(row + 112, failure);
            }

            /** @brief 03afffd0：112B player根变体的两个分组typed7数组及三组普通原始索引。 */
            bool player_variant(std::uint64_t variant, diagnostics::Failure &failure) {
                for (std::size_t group = 0; group < 2; ++group) {
                    const auto descriptor = variant + group * 16;
                    std::size_t count;
                    if (!field_count(source, descriptor + 8, descriptor, false, count, failure) ||
                        !source.read_fields(descriptor + 8,
                            count,
                            16,
                            7,
                            false,
                            [&](std::uint64_t rows, diagnostics::Failure &failure) {
                        for (std::size_t index = 0; index < count; ++index) {
                            const auto row = rows + index * 16;
                            std::size_t animation_count;
                            if (!field_count(source, row + 8, row + 4, false, animation_count, failure) ||
                                !source.read_fields(row + 8,
                                    animation_count,
                                    8,
                                    7,
                                    false,
                                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                                return animations(slots, animation_count, failure);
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
                return raw_field(source, variant, 32, 40, 4, 4, 3, false, failure) &&
                    raw_field(source, variant, 48, 56, 4, 4, 3, false, failure) &&
                    raw_field(source, variant, 64, 72, 2, 4, 3, false, failure);
            }

            SourceState &source;
            std::uint64_t mode = 0;
        };
    }

    bool read_gameplay_behavior(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 97:
            return sequence(source, header, failure);
        case 100:
            return AnimSetReader(source).read(header, failure);
        case 101:
            return animation_state_machine(source, header, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 gameplay behavior dispatch"};
            return false;
        }
    }
}
