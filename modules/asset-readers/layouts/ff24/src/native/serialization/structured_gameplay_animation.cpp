#include "structured_gameplay_animation.hpp"
#include "source_state.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool raw_array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> data;
            return source.read_array(slot, count, element_bytes, alignment_mask, presence, data, failure);
        }

        bool raw_field(SourceState &source,
            std::uint64_t header,
            std::size_t pointer_offset,
            std::size_t count_offset,
            std::size_t count_width,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            diagnostics::Failure &failure) {
            std::uint64_t count;
            return source.value(header + count_offset, count_width, count, failure) &&
                raw_array(source, header + pointer_offset, count, element_bytes, alignment_mask, false, failure);
        }

        bool asset_slots(SourceState &source,
            std::uint64_t first,
            std::size_t count,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_asset(first + index * 8, kind, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 03add0c0：48B分类状态行的脚本索引数组、流11原始字及presence条件行。 */
        bool class_state(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            if (!raw_field(source, row, 24, 17, 1, 8, 3, failure) || !source.push_stream(11, failure) ||
                !source.read_counted_payload(row, 32, 17, 1, 8, 7, failure) || !source.pop_stream(failure)) {
                return false;
            }
            std::uint64_t count;
            return source.value(row + 18, 1, count, failure) &&
                source.read_fields(
                    row + 40, count, 16, 7, true, [&](std::uint64_t conditions, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_counted_payload(conditions + index * 16, 8, 4, 1, 8, 3, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        /** @brief 03add280：24B分类描述符的两组48B行；它们在流11的字段没有typed内容。 */
        bool class_descriptor(SourceState &source, std::uint64_t descriptor, diagnostics::Failure &failure) {
            std::uint64_t state_count, alias_count;
            if (!source.value(descriptor + 4, 2, state_count, failure) ||
                !source.read_fields(descriptor + 8,
                    state_count,
                    48,
                    7,
                    false,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < state_count; ++index) {
                    if (!class_state(source, rows + index * 48, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.value(descriptor + 6, 2, alias_count, failure)) {
                return false;
            }
            return source.read_fields(
                descriptor + 16, alias_count, 48, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < alias_count; ++index) {
                    const auto row = rows + index * 48;
                    if (!source.read_counted_payload(row, 16, 8, 4, 4, 3, failure, true) ||
                        !source.push_stream(11, failure) ||
                        !source.read_counted_payload(row, 32, 8, 4, 8, 7, failure, true) ||
                        !source.pop_stream(failure) || !source.push_stream(11, failure) ||
                        !source.read_counted_payload(row, 40, 8, 4, 8, 7, failure, true) ||
                        !source.pop_stream(failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        bool animation_class(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_fields(
                    header + 8, 1, 24, 7, false, [&](std::uint64_t descriptor, diagnostics::Failure &failure) {
                return class_descriptor(source, descriptor, failure);
            }, failure)) {
                return false;
            }
            for (const auto offset : {32u, 40u, 48u}) {
                if (!raw_field(source, header, offset, 24, 2, 4, 3, failure)) {
                    return false;
                }
            }
            std::uint64_t count;
            return raw_field(source, header, 56, 26, 2, 4, 3, failure) &&
                source.value(header + 26, 2, count, failure) &&
                source.read_fields(header + 64,
                    count,
                    8,
                    7,
                    false,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return asset_slots(source, slots, count, 62, failure);
            },
                    failure) &&
                raw_field(source, header, 72, 26, 2, 4, 3, failure);
        }

        /** @brief 03affdc0：固定32B查找行，两个ordinary子数组分别使用行+4/+8的u32数量。 */
        bool player_lookup(SourceState &source, std::uint64_t slot, std::size_t count, diagnostics::Failure &failure) {
            return source.read_fields(slot, count, 32, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 32;
                    if (!raw_field(source, row, 16, 4, 4, 4, 3, failure) ||
                        !raw_field(source, row, 24, 8, 4, 4, 3, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }

        bool player_animation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            if (!source.read_counted_payload(header, 48, 8, 4, 136, 7, failure) ||
                !player_lookup(source, header + 56, 127, failure) ||
                !player_lookup(source, header + 64, 100, failure)) {
                return false;
            }
            std::uint64_t count;
            if (!source.value(header + 12, 4, count, failure) ||
                !source.read_fields(header + 72,
                    count,
                    24,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto row = rows + index * 24;
                    if (!raw_field(source, row, 8, 0, 4, 68, 3, failure) ||
                        !raw_field(source, row, 16, 4, 4, 6, 1, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 80, 16, 4, 12, 3, failure) ||
                !source.read_counted_payload(header, 88, 20, 4, 4, 1, failure) ||
                !source.value(header + 24, 4, count, failure) ||
                !source.read_fields(header + 96,
                    count,
                    16,
                    7,
                    true,
                    [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_counted_payload(rows + index * 16, 8, 0, 4, 2, 1, failure)) {
                        return false;
                    }
                }
                return true;
            },
                    failure) ||
                !source.read_counted_payload(header, 104, 28, 4, 16, 1, failure) ||
                !source.read_counted_payload(header, 112, 32, 4, 4, 1, failure) ||
                !source.read_counted_payload(header, 120, 8, 4, 2, 1, failure) ||
                !source.read_counted_payload(header, 128, 36, 4, 2, 1, failure) ||
                !source.read_counted_payload(header, 136, 8, 4, 2, 1, failure) ||
                !source.read_counted_payload(header, 144, 40, 4, 2, 1, failure) ||
                !source.value(header + 152, 4, count, failure)) {
                return false;
            }
            return source.read_fields(
                header + 160, count, 8, 7, false, [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return asset_slots(source, slots, count, 7, failure);
            }, failure);
        }

        /** @brief 原生mayhem数据长度使用u32乘法回绕；随后才零扩展为字节数。 */
        bool product_bytes(SourceState &source,
            std::uint64_t slot,
            std::uint64_t first_at,
            std::uint64_t second_at,
            std::optional<std::uint64_t> third_at,
            diagnostics::Failure &failure) {
            std::uint64_t first, second;
            if (!source.value(first_at, 4, first, failure) || !source.value(second_at, 4, second, failure)) {
                return false;
            }
            auto bytes = static_cast<std::uint32_t>(first) * static_cast<std::uint32_t>(second);
            if (third_at) {
                std::uint64_t third;
                if (!source.value(*third_at, 4, third, failure)) {
                    return false;
                }
                bytes *= static_cast<std::uint32_t>(third);
            }
            return raw_array(source, slot, bytes, 1, 63, false, failure);
        }

        bool auxiliary_records(
            SourceState &source, std::uint64_t slot, std::uint64_t owner, diagnostics::Failure &failure) {
            std::uint64_t count, channels;
            if (!source.value(owner + 8, 4, count, failure) || !source.value(owner + 35, 1, channels, failure)) {
                return false;
            }
            const auto values = static_cast<std::uint32_t>(count) * static_cast<std::uint32_t>(channels);
            return raw_array(source, slot, values, 24, 3, false, failure);
        }

        /** @brief 03af7460：72B动画数据的两个字节区、四组u16和原始24B记录。 */
        bool animation_data72(
            SourceState &source, std::uint64_t data, std::uint64_t owner, diagnostics::Failure &failure) {
            if (!product_bytes(source, data + 16, data + 8, data, std::nullopt, failure) ||
                !product_bytes(source, data + 24, data + 12, data + 4, std::nullopt, failure)) {
                return false;
            }
            std::uint64_t first_length, second_length, count;
            return source.value(data + 8, 4, first_length, failure) &&
                raw_array(source, data + 32, first_length / 3, 2, 1, false, failure) &&
                source.value(data + 12, 4, second_length, failure) &&
                raw_array(source, data + 40, second_length / 3, 2, 1, false, failure) &&
                source.value(owner + 8, 4, count, failure) &&
                raw_array(source, data + 48, count, 2, 1, false, failure) &&
                raw_array(source, data + 56, count, 2, 1, false, failure) &&
                auxiliary_records(source, data + 64, owner, failure);
        }

        /** @brief 03af7740：32B动画描述符，其数量乘积仍是原生u32。 */
        bool animation_data32(
            SourceState &source, std::uint64_t data, std::uint64_t owner, diagnostics::Failure &failure) {
            return product_bytes(source, data + 8, owner + 12, data, std::nullopt, failure) &&
                product_bytes(source, data + 16, data + 4, owner + 12, std::nullopt, failure) &&
                auxiliary_records(source, data + 24, owner, failure);
        }

        /** @brief 03af7c00/03af7d80：40B与24B曲线描述符的独立字段，不求值曲线。 */
        bool animation_curve(SourceState &source,
            std::uint64_t data,
            std::uint64_t owner,
            bool extended,
            diagnostics::Failure &failure) {
            if (!extended) {
                return product_bytes(source, data, data + 12, data + 8, owner + 12, failure);
            }
            std::uint64_t count, bytes;
            return product_bytes(source, data, data + 32, data + 24, std::nullopt, failure) &&
                source.value(data + 28, 4, count, failure) &&
                raw_array(source, data + 8, count, 2, 1, false, failure) &&
                source.value(data + 24, 4, bytes, failure) &&
                raw_array(source, data + 16, bytes / 3, 2, 1, false, failure);
        }

        bool mayhem_animation(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            std::uint64_t compressed, notifications;
            if (!source.value(row + 33, 1, compressed, failure) ||
                !source.read_fields(row,
                    1,
                    compressed ? 72 : 32,
                    7,
                    false,
                    [&](std::uint64_t data, diagnostics::Failure &failure) {
                return compressed ? animation_data72(source, data, row, failure)
                                  : animation_data32(source, data, row, failure);
            },
                    failure) ||
                !source.value(row + 24, 4, notifications, failure) ||
                !source.read_notifications(row + 40, notifications, true, failure)) {
                return false;
            }
            return source.read_fields(
                row + 48, 1, compressed ? 40 : 24, 7, false, [&](std::uint64_t data, diagnostics::Failure &failure) {
                return animation_curve(source, data, row, compressed != 0, failure);
            }, failure);
        }

        bool mayhem(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            std::uint64_t model_count, animation_count;
            if (!asset_slots(source, header + 8, 2, 9, failure) ||
                !source.value(header + 24, 4, model_count, failure) ||
                !source.read_fields(header + 32,
                    model_count,
                    8,
                    7,
                    false,
                    [&](std::uint64_t slots, diagnostics::Failure &failure) {
                return asset_slots(source, slots, model_count, 9, failure);
            },
                    failure) ||
                !source.value(header + 40, 4, animation_count, failure) ||
                !source.read_fields(
                    header + 48, animation_count, 56, 7, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < animation_count; ++index) {
                    if (!mayhem_animation(source, rows + index * 56, failure)) {
                        return false;
                    }
                }
                return true;
            }, failure)) {
                return false;
            }
            return raw_field(source, header, 64, 56, 4, 8, 3, failure);
        }
    }

    bool read_gameplay_animation(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure) {
        switch (kind) {
        case 10:
            return mayhem(source, header, failure);
        case 56:
            return animation_class(source, header, failure);
        case 57:
            return player_animation(source, header, failure);
        default:
            failure = {"invalid_fastfile", "Unsupported FF24 gameplay animation dispatch"};
            return false;
        }
    }
}
