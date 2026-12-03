#include "structured_techniques.hpp"
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        bool array(SourceState &source,
            std::uint64_t slot,
            std::size_t count,
            std::size_t element_bytes,
            std::size_t alignment_mask,
            bool presence,
            diagnostics::Failure &failure) {
            std::optional<std::uint64_t> payload;
            return source.read_array(slot, count, element_bytes, alignment_mask, presence, payload, failure);
        }

        /** @brief 四种88B私有shader使用相同字段：+8为CString，+40为16B数据引用。
         * @note 对应03af73a0/03af5f10/03af5c90/03af5fd0；沿用调用者的原生字段上下文。
         */
        bool technique_shader(SourceState &source, std::uint64_t shader, diagnostics::Failure &failure) {
            if (!source.read_string(shader + 8, failure) || !source.read_data_reference(shader + 40, failure)) {
                return false;
            }
            source.describe_field(shader + 8, "name");
            source.describe_field(shader + 40, "bytecode", "u32(+0x30) when bit 31 of u32(+0x34) is set");
            source.describe_field(shader + 48, "bytecode_length");
            source.describe_field(shader + 52, "bytecode_flags");
            return true;
        }

        /** @brief 03af68d0：168B私有记录按原始顺序读取presence数组与四个独立shader槽。 */
        bool technique(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            std::uint64_t row_count, column_count;
            if (!source.value(record + 117, 1, row_count, failure) ||
                !source.value(record + 15, 1, column_count, failure) ||
                !array(source, record + 24, row_count * column_count, 16, 7, true, failure) ||
                !array(source, record + 64, 1, 10, 0, false, failure)) {
                return false;
            }
            source.describe_field(record + 15, "pipeline_variant_columns");
            source.describe_field(record + 24, "pipeline_entries", "u8(+0x0f) × u8(+0x75)");
            source.describe_field(record + 117, "pipeline_variant_rows");
            for (const auto offset : {72u, 80u, 88u, 96u}) {
                if (!source.read_fields(
                        record + offset, 1, 88, 7, false, [&](std::uint64_t shader, diagnostics::Failure &failure) {
                    return technique_shader(source, shader, failure);
                }, failure)) {
                    return false;
                }
            }
            std::uint64_t trailing_count;
            if (!array(source, record + 120, row_count, 5, 0, true, failure) ||
                !source.value(record + 109, 1, trailing_count, failure) ||
                !array(source, record + 152, trailing_count, 8, 1, true, failure)) {
                return false;
            }
            source.describe_field(record + 120, "field_78", "u8(+0x75)");
            source.describe_field(record + 152, "field_98", "u8(+0x6d)");
            return true;
        }

        /** @brief 03ae3170/03ae2fa0：80B变体内+16为64B代码描述，+24指向u32(+32)字节。
         * @note 旧适配中的28f8750/28f8770仅为无副作用挂钩，不读取字段或改写来源槽。
         */
        bool compute_variant(SourceState &source, std::uint64_t variant, diagnostics::Failure &failure) {
            std::uint64_t byte_count;
            return source.read_string(variant + 8, failure) && source.value(variant + 32, 4, byte_count, failure) &&
                array(source, variant + 24, byte_count, 1, 3, false, failure);
        }

        bool compute_variant_pointer(SourceState &source, std::uint64_t slot, diagnostics::Failure &failure) {
            return source.read_fields(slot, 1, 80, 7, false, [&](std::uint64_t variant, diagnostics::Failure &failure) {
                return compute_variant(source, variant, failure);
            }, failure);
        }

        /** @brief 03af27c0：72B私有记录的+8为CString，+24为u32(+32)个原始字节。 */
        bool library_record(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            std::uint64_t byte_count;
            return source.read_string(record + 8, failure) && source.value(record + 32, 4, byte_count, failure) &&
                array(source, record + 24, byte_count, 1, 3, false, failure);
        }
    }

    bool read_technique_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t first_mask, second_mask;
        if (!source.value(header + 24, 8, first_mask, failure) || !source.value(header + 32, 8, second_mask, failure)) {
            return false;
        }
        const auto count = static_cast<std::size_t>(std::popcount(first_mask) + std::popcount(second_mask));
        const auto loaded = source.read_fields(
            header + 40, count, 8, 7, false, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_fields(pointers + index * 8,
                        1,
                        168,
                        7,
                        false,
                        [&](std::uint64_t record, diagnostics::Failure &failure) {
                    return technique(source, record, failure);
                },
                        failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
        if (loaded) {
            source.describe_field(header + 24, "mask_0_63");
            source.describe_field(header + 32, "mask_64_127");
            source.describe_field(header + 40, "techniques", "popcount(u64(+0x18)) + popcount(u64(+0x20))");
        }
        return loaded;
    }

    bool read_compute_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!source.read_string(header + 8, failure) || !compute_variant_pointer(source, header + 16, failure) ||
            !compute_variant_pointer(source, header + 24, failure)) {
            return false;
        }
        std::uint64_t count;
        if (!source.value(header + 32, 4, count, failure)) {
            return false;
        }
        return source.read_fields(
            header + 40, count, 8, 7, false, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!compute_variant_pointer(source, pointers + index * 8, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool read_library_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t byte_count, record_count;
        if (!source.read_string(header + 8, failure) || !source.value(header + 32, 4, byte_count, failure) ||
            !array(source, header + 24, byte_count, 1, 3, false, failure) ||
            !source.value(header + 64, 4, record_count, failure)) {
            return false;
        }
        return source.read_fields(
            header + 72, record_count, 8, 7, false, [&](std::uint64_t pointers, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < record_count; ++index) {
                if (!source.read_fields(pointers + index * 8,
                        1,
                        72,
                        7,
                        false,
                        [&](std::uint64_t record, diagnostics::Failure &failure) {
                    return library_record(source, record, failure);
                },
                        failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }
}
