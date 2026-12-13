#include "blend_space.hpp"
#include "serialization/structured_layouts.hpp"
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
        const auto &record = *memory.root_layout(116).structured;
        const auto &entries = *record.child("entries");
        const auto &triangles = *record.child("triangle_indices");
        ByteSpan header;
        std::uint32_t child_count, index_count, flags;
        if (!memory.bytes(header_at, record.layout.size, header, failure) ||
            !u32(header, entries.count_offset, child_count, failure) ||
            !u32(header, triangles.count_offset, index_count, failure) ||
            !u32(header, entries.selector_offset, flags, failure)) {
            return false;
        }
        const auto &row_layout = *entries.array_element(flags);
        const auto &asset = *row_layout.child("asset");
        const auto &values = *row_layout.child("values");
        const auto &coordinates = values.element->layout;
        BlendSpace result;
        result.header.assign(header.begin(), header.end());
        result.one_dimensional = (flags & record.constants.find("one_dimensional_mask")->second) != 0;
        result.recursive = &row_layout != entries.element;
        for (std::size_t index = 0; index < result.scriptstrings.size(); ++index) {
            if (!u32(header,
                    record.layout.at(serialization::blend_space_script_string_fields[index]),
                    result.scriptstrings[index],
                    failure) ||
                !source_float(header,
                    record.layout.at(serialization::blend_space_range_fields[index]),
                    result.ranges[index],
                    failure)) {
                return false;
            }
        }
        std::optional<std::size_t> children_at, indices_at;
        if (!memory.resolve(
                header_at + entries.offset, std::size_t(child_count) * entries.stride, children_at, failure) ||
            !memory.resolve(
                header_at + triangles.offset, std::size_t(index_count) * triangles.stride, indices_at, failure)) {
            return false;
        }
        if ((child_count && !children_at) || (index_count && !indices_at)) {
            failure = {"missing_dependency", "FF24 BlendSpace declares an array with a null original pointer"};
            return false;
        }
        const auto &target_layout = memory.root_layout(asset.kind);
        for (std::size_t index = 0; index < child_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ByteSpan row;
            std::uint32_t selector;
            BlendSpaceChild child;
            const auto at = *children_at + index * entries.stride;
            child.kind = asset.kind;
            if (!memory.bytes(at, entries.stride, row, failure) ||
                !u32(row, values.offset + coordinates.at("alias_selector"), selector, failure) ||
                !source_float(row, values.offset + coordinates.at("coordinate_x"), child.coordinate[0], failure) ||
                !source_float(row, values.offset + coordinates.at("coordinate_y"), child.coordinate[1], failure) ||
                !memory.resolve_asset(at + asset.offset, asset.kind, target_layout.size, child.header, failure)) {
                return false;
            }
            child.alias_selector = std::bit_cast<std::int32_t>(selector);
            child.row.assign(row.begin(), row.end());
            if (child.header) {
                child.key = target_layout.fixed_key.value_or(0);
                ByteSpan target;
                if (target_layout.key_offset &&
                    (!memory.bytes(*child.header, target_layout.size, target, failure) ||
                        !u64(target, *target_layout.key_offset, child.key, failure))) {
                    return false;
                }
            }
            result.children.push_back(std::move(child));
        }
        if (index_count) {
            ByteSpan indices;
            if (!memory.bytes(*indices_at, std::size_t(index_count) * triangles.stride, indices, failure)) {
                return false;
            }
            const auto value_offset = triangles.element->layout.at("value");
            for (std::size_t index = 0; index < index_count; ++index) {
                std::uint32_t value;
                if (!u32(indices, index * triangles.stride + value_offset, value, failure)) {
                    return false;
                }
                result.triangle_indices.push_back(value);
            }
        }
        output = std::move(result);
        return true;
    }

}
