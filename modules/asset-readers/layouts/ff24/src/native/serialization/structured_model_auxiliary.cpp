#include "structured_model_auxiliary.hpp"
#include "source_state.hpp"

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

        /** @brief 03b14360：每80B子行压入原始stream13，三维数量先按u32连乘回绕再扩宽乘16。 */
        bool vector_row(SourceState &source, std::uint64_t row, diagnostics::Failure &failure) {
            if (!source.push_stream(13, failure)) {
                return false;
            }
            std::uint64_t first, second, third;
            if (!source.value(row + 48, 4, first, failure) || !source.value(row + 52, 4, second, failure) ||
                !source.value(row + 56, 4, third, failure)) {
                return false;
            }
            const auto count = static_cast<std::uint32_t>(third) * static_cast<std::uint32_t>(first) *
                static_cast<std::uint32_t>(second);
            return array(source, row, count, 16, 3, false, failure) && source.pop_stream(failure);
        }

        /** @brief 03b1f7f0：已在232B父行内的200B记录，六个qword数量控制presence本地点数组。
         * @note count×8按原生64位回绕；这些点不是typed106引用，不取游戏运行缓存。
         */
        bool response_points(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < 6; ++index) {
                const auto count_at = header + 24 + index * 32;
                std::uint64_t count;
                if (!source.value(count_at, 8, count, failure) ||
                    !array(source, count_at + 8, count << 3, 1, 3, true, failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 440B行的两组三个24B单元只处理各单元首个typed106槽，不再取固定单元字节。 */
        bool dynamic_record(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            for (const auto first_offset : {272u, 352u}) {
                for (std::size_t index = 0; index < 3; ++index) {
                    if (!source.read_asset(record + first_offset + index * 24, 106, failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
    }

    bool read_vector_field(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t count;
        if (!source.value(header + 52, 4, count, failure)) {
            return false;
        }
        return source.read_fields(
            header + 8, count, 80, 15, false, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!vector_row(source, rows + index * 80, failure)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    bool read_particle_simulation(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        if (!source.read_asset(header + 8, 11, failure) ||
            !source.read_counted_payload(header, 80, 64, 4, 32, 31, failure)) {
            return false;
        }
        std::uint64_t count, first_flag, second_flag;
        if (!source.value(header + 64, 4, count, failure) || !source.value(header + 74, 1, first_flag, failure) ||
            !array(source, header + 88, first_flag ? count : 0, 8, 7, true, failure) ||
            !source.value(header + 75, 1, second_flag, failure) ||
            !array(source, header + 96, second_flag ? count : 0, 2, 0, true, failure)) {
            return false;
        }
        return source.read_counted_payload(header, 104, 24, 4, 8, 3, failure) &&
            source.read_counted_payload(header, 112, 60, 4, 16, 3, failure);
    }

    bool read_procedural_bones(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t count;
        if (!source.value(header + 24, 2, count, failure) ||
            !source.read_fields(
                header + 8, count, 232, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                const auto record = rows + index * 232;
                std::uint64_t selector;
                if (!source.check_cancel(failure) || !source.value(record, 1, selector, failure)) {
                    return false;
                }
                if (selector == 5 && !response_points(source, record + 32, failure)) {
                    return false;
                }
            }
            return true;
        }, failure)) {
            return false;
        }
        return source.read_counted_payload(header, 16, 32, 1, 108, 3, failure) &&
            source.read_counted_payload(header, 40, 30, 2, 4, 3, failure) &&
            source.read_counted_payload(header, 48, 36, 1, 4, 3, failure);
    }

    bool read_dynamic_bones(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        std::uint64_t count;
        if (!source.value(header + 8, 4, count, failure) ||
            !source.read_fields(
                header + 16, count, 440, 7, true, [&](std::uint64_t rows, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!dynamic_record(source, rows + index * 440, failure)) {
                    return false;
                }
            }
            return true;
        }, failure)) {
            return false;
        }
        return source.read_counted_payload(header, 32, 24, 4, 12, 3, failure) &&
            source.read_counted_payload(header, 48, 44, 4, 36, 3, failure) &&
            source.read_counted_payload(header, 64, 56, 4, 44, 3, failure) &&
            source.read_counted_payload(header, 80, 72, 4, 4, 3, failure);
    }

    bool read_model_detail_collision(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return source.read_counted_payload(header, 16, 8, 4, 1, 15, failure) &&
            source.read_counted_payload(header, 32, 24, 4, 4, 3, failure);
    }
}
