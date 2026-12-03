#include "blend_space.hpp"
#include "types.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>

namespace qcodex::asset_readers::ff24::native {
    namespace {
        bool source_float(ByteSpan bytes, std::size_t offset, float &output, diagnostics::Failure &failure) {
            std::uint32_t bits;
            if (!u32(bytes, offset, bits, failure)) {
                return false;
            }
            output = std::bit_cast<float>(bits);
            return true;
        }
    }
    bool read_blend_space(const serialization::Memory &memory,
        std::size_t header_at,
        BlendSpace &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ByteSpan header;
        std::uint32_t child_count, index_count;
        if (!memory.bytes(header_at, 96, header, failure) || !u32(header, 40, child_count, failure) ||
            !u32(header, 56, index_count, failure)) {
            return false;
        }
        BlendSpace result;
        result.header.assign(header.begin(), header.end());
        result.one_dimensional = (header[76] & 1) != 0;
        result.recursive = (header[76] & 2) != 0;
        constexpr std::array<std::size_t, 4> string_offsets{8, 12, 60, 80};
        for (std::size_t index = 0; index < 4; ++index) {
            if (!u32(header, string_offsets[index], result.scriptstrings[index], failure) ||
                !source_float(header, 16 + index * 4, result.ranges[index], failure)) {
                return false;
            }
        }
        std::optional<std::size_t> children_at, indices_at;
        if (!memory.resolve(header_at + 32, std::size_t(child_count) * 24, children_at, failure) ||
            !memory.resolve(header_at + 48, std::size_t(index_count) * 4, indices_at, failure)) {
            return false;
        }
        if ((child_count && !children_at) || (index_count && !indices_at)) {
            failure = {"missing_dependency", "FF24 BlendSpace declares an array with a null original pointer"};
            return false;
        }
        for (std::size_t index = 0; index < child_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ByteSpan row;
            std::uint32_t selector;
            BlendSpaceChild child;
            const auto at = *children_at + index * 24;
            child.kind = result.recursive ? 116 : 7;
            if (!memory.bytes(at, 24, row, failure) || !u32(row, 8, selector, failure) ||
                !source_float(row, 12, child.coordinate[0], failure) ||
                !source_float(row, 16, child.coordinate[1], failure) ||
                !memory.resolve_asset(at, child.kind, asset_types[child.kind].size, child.header, failure)) {
                return false;
            }
            child.alias_selector = std::bit_cast<std::int32_t>(selector);
            child.row.assign(row.begin(), row.end());
            if (child.header) {
                ByteSpan target;
                if (!memory.bytes(*child.header, 8, target, failure) || !u64(target, 0, child.key, failure)) {
                    return false;
                }
            }
            result.children.push_back(std::move(child));
        }
        if (index_count) {
            ByteSpan indices;
            if (!memory.bytes(*indices_at, std::size_t(index_count) * 4, indices, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < index_count; ++index) {
                std::uint32_t value;
                if (!u32(indices, index * 4, value, failure)) {
                    return false;
                }
                result.triangle_indices.push_back(value);
            }
        }
        output = std::move(result);
        return true;
    }

}
