#pragma once
#include "source_state.hpp"
#include <bit>

namespace qcodex::asset_readers::ff24::native::serialization::table_fields {
    using RowReader = std::function<bool(std::uint64_t, std::size_t, diagnostics::Failure &)>;

    /** @brief 只在本地物化数组时核验 i32，空槽及普通别名保留原绑定入口。 */
    inline bool signed_local_count(SourceState &source,
        std::uint64_t slot,
        std::uint64_t count_at,
        bool presence,
        std::size_t &count,
        diagnostics::Failure &failure) {
        std::uint64_t present, raw_count;
        if (!source.value(slot, 8, present, failure)) {
            return false;
        }
        if (!present || (!presence && present != shared_inline && present != private_inline)) {
            count = 0;
            return true;
        }
        if (!source.value(count_at, 4, raw_count, failure)) {
            return false;
        }
        const auto signed_count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(raw_count));
        if (signed_count < 0) {
            failure = {"invalid_fastfile", "FF24 gameplay presence array has a negative row count"};
            return false;
        }
        count = static_cast<std::size_t>(signed_count);
        return true;
    }

    /** @brief 仅在非空的新inline/presence字段上读原生数量；alias不解释无关数量。
     * @note signed_count同时覆盖DDL的i16和i32；对齐及共享区由唯一SourceState持有。
     * 原始u64数量的乘法保留64位回绕；较窄数量仍交SourceState检查扩宽乘积。
     */
    inline bool counted_fields(SourceState &source,
        std::uint64_t header,
        std::size_t pointer_offset,
        std::size_t count_offset,
        std::size_t count_width,
        std::size_t element_size,
        std::size_t alignment_mask,
        bool presence,
        bool signed_count,
        const RowReader &read_rows,
        diagnostics::Failure &failure,
        std::uint32_t extra_count = 0) {
        std::uint64_t encoded;
        const auto slot = header + pointer_offset;
        if (!source.value(slot, 8, encoded, failure)) {
            return false;
        }
        if (!encoded) {
            return true;
        }
        if (!presence && encoded != shared_inline && encoded != private_inline) {
            return source.alias(slot, false, failure);
        }
        std::uint64_t count;
        if (!source.value(header + count_offset, count_width, count, failure)) {
            return false;
        }
        count = CountedPayload::element_count(count, extra_count);
        if (signed_count && (count & (std::uint64_t{1} << (count_width * 8 - 1)))) {
            failure = {"invalid_fastfile", "FF24 table field has a negative element count"};
            return false;
        }
        const auto payload_count = count_width == 8 ? count * element_size : count;
        const auto payload_stride = count_width == 8 ? 1 : element_size;
        return source.read_fields(slot,
            payload_count,
            payload_stride,
            alignment_mask,
            presence,
            [&](std::uint64_t rows, diagnostics::Failure &failure) {
            return read_rows(rows, static_cast<std::size_t>(count), failure);
        },
            failure);
    }

    inline bool counted_bytes(SourceState &source,
        std::uint64_t header,
        std::size_t pointer_offset,
        std::size_t count_offset,
        std::size_t count_width,
        std::size_t element_size,
        std::size_t alignment_mask,
        bool presence,
        bool signed_count,
        diagnostics::Failure &failure) {
        return counted_fields(source,
            header,
            pointer_offset,
            count_offset,
            count_width,
            element_size,
            alignment_mask,
            presence,
            signed_count,
            [](std::uint64_t, std::size_t, diagnostics::Failure &) {
            return true;
        },
            failure);
    }

    inline bool string_slots(SourceState &source,
        std::uint64_t header,
        std::size_t pointer_offset,
        std::size_t count_offset,
        std::size_t count_width,
        bool signed_count,
        diagnostics::Failure &failure) {
        return counted_fields(source,
            header,
            pointer_offset,
            count_offset,
            count_width,
            8,
            7,
            false,
            signed_count,
            [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &failure) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_string(rows + index * 8, failure)) {
                    return false;
                }
            }
            return true;
        },
            failure);
    }

}
