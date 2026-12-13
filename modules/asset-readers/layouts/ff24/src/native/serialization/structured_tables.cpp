#include "structured_tables.hpp"
#include "string_table.hpp"
#include "structured_table_fields.hpp"

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using namespace table_fields;

        /** @brief 按列描述的顺序消费索引数组及标签选择的值。 */
        bool table_column(SourceState &source,
            std::uint64_t column,
            const string_table::Layout &layout,
            diagnostics::Failure &failure) {
            using string_table::Encoding;
            for (const auto step : layout.column.read_order) {
                const auto field = string_table::column_children[step];
                const auto slot = layout.column.at(field);
                const auto count = layout.column.count_at(field);
                if (field != "values") {
                    if (!counted_bytes(source,
                            column,
                            slot,
                            count,
                            2,
                            layout.index_stride,
                            layout.index_alignment - 1,
                            false,
                            false,
                            failure)) {
                        return false;
                    }
                    continue;
                }
                std::uint64_t tag;
                if (!source.value(column + layout.column.at("tag"), 1, tag, failure)) {
                    return false;
                }
                const auto &value = layout.values[tag];
                if (value.encoding == Encoding::unknown || value.encoding == Encoding::cstring) {
                    if (!string_slots(source, column, slot, count, 2, false, failure)) {
                        return false;
                    }
                } else if (!counted_bytes(
                               source, column, slot, count, 2, value.stride, value.stride - 1, false, false, failure)) {
                    return false;
                }
            }
            return true;
        }
    }

    bool read_string_table(
        SourceState &source, std::uint64_t header, const string_table::Layout &layout, diagnostics::Failure &failure) {
        // 03b11560 / 03b11690：列计数与原始索引表计数均为i32，不使用行列乘积。
        for (const auto step : layout.root.read_order) {
            const auto field = string_table::root_children[step];
            const auto slot = layout.root.at(field);
            const auto count_offset = layout.root.count_at(field);
            if (field == "columns") {
                if (!counted_fields(source,
                        header,
                        slot,
                        count_offset,
                        4,
                        layout.column.size,
                        layout.column_alignment - 1,
                        false,
                        true,
                        [&](std::uint64_t columns, std::size_t count, diagnostics::Failure &failure) {
                    for (std::size_t column = 0; column < count; ++column) {
                        if (!source.check_cancel(failure) ||
                            !table_column(source, columns + column * layout.column.size, layout, failure)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure)) {
                    return false;
                }
            } else if (!counted_bytes(source,
                           header,
                           slot,
                           count_offset,
                           4,
                           layout.auxiliary_stride,
                           layout.auxiliary_alignment - 1,
                           false,
                           true,
                           failure)) {
                return false;
            }
        }
        return true;
    }
}
