#include "structured_techniques.hpp"
#include "source_state.hpp"
#include "../shader_layouts.hpp"
#include <algorithm>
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

        /// @brief 四种私有 shader 沿用调用点的逻辑流和字段上下文。
        bool technique_shader(SourceState &source, std::uint64_t shader, diagnostics::Failure &failure) {
            const auto &layouts = source.shader_layouts();
            const auto &layout = layouts.shader;
            const auto data = layout.at("bytecode");
            const auto flags = layout.at("bytecode_flags");
            const auto length = layout.count_at("bytecode");
            for (const auto step : layout.read_order) {
                const auto field = shader_descriptor_children[step];
                if (field == "name") {
                    if (!source.read_string(shader + layout.at(field), failure)) {
                        return false;
                    }
                } else if (!source.read_data_reference(shader + data,
                               shader + flags,
                               shader + length,
                               layouts.resident_mask,
                               layouts.resident_alignment,
                               failure)) {
                    return false;
                }
            }
            source.describe_field(shader + layout.at("name"), "name");
            source.describe_field(
                shader + data, "bytecode", "bytecode_length when bytecode_flags selects resident data");
            source.describe_field(shader + length, "bytecode_length");
            source.describe_field(shader + flags, "bytecode_flags");
            return true;
        }

        /// @brief 03af68d0：按声明顺序处理 presence 数组及各私有着色器槽。
        bool technique(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            const auto &layouts = source.shader_layouts();
            const auto &layout = layouts.technique;
            for (const auto step : layout.read_order) {
                const auto field = technique_children[step];
                const auto at = record + layout.at(field);
                const auto it = std::ranges::find(technique_arrays, field);
                if (it == std::end(technique_arrays)) {
                    if (!source.read_fields(at,
                            1,
                            layouts.shader.size,
                            layouts.shader_alignment - 1,
                            false,
                            [&](std::uint64_t shader, diagnostics::Failure &issue) {
                        return technique_shader(source, shader, issue);
                    },
                            failure)) {
                        return false;
                    }
                    continue;
                }
                const auto index = static_cast<std::size_t>(it - std::begin(technique_arrays));
                const bool presence = field != "pipeline_defaults";
                std::uint64_t count = 1;
                if (presence && !source.value(record + layout.count_at(field), 1, count, failure)) {
                    return false;
                }
                if (field == "pipeline_entries") {
                    std::uint64_t columns;
                    if (!source.value(record + layout.at("pipeline_variant_columns"), 1, columns, failure)) {
                        return false;
                    }
                    count *= columns;
                }
                if (!array(source,
                        at,
                        count,
                        layouts.technique_rows[index].size,
                        layouts.technique_row_alignments[index] - 1,
                        presence,
                        failure)) {
                    return false;
                }
                if (field == "pipeline_entries") {
                    source.describe_field(at, field, "pipeline_variant_columns × row count");
                } else if (field == "variant_rows") {
                    source.describe_field(at, "field_78", "variant row count");
                } else if (field == "arguments") {
                    source.describe_field(at, "field_98", "argument count");
                }
            }
            source.describe_field(record + layout.at("pipeline_variant_columns"), "pipeline_variant_columns");
            source.describe_field(record + layout.count_at("pipeline_entries"), "pipeline_variant_rows");
            return true;
        }

        bool shader_payload(SourceState &source,
            std::uint64_t record,
            const iw_fastfile::RecordLayout &layout,
            diagnostics::Failure &failure) {
            std::uint64_t size;
            return source.value(record + layout.count_at("payload"), 4, size, failure) &&
                array(source,
                    record + layout.at("payload"),
                    size,
                    1,
                    source.shader_layouts().payload_alignment - 1,
                    false,
                    failure);
        }

        /// @brief 03ae3170/03ae2fa0 与 03af27c0 的子体读法相同，尺寸和字段归各自布局。
        bool shader_record(SourceState &source,
            std::uint64_t slot,
            const iw_fastfile::RecordLayout &layout,
            diagnostics::Failure &failure) {
            return source.read_fields(slot,
                1,
                layout.size,
                source.shader_layouts().record_alignment - 1,
                false,
                [&](std::uint64_t record, diagnostics::Failure &issue) {
                for (const auto index : layout.read_order) {
                    const auto name = shader_record_children[index];
                    const bool ok = name == "name" ? source.read_string(record + layout.at(name), issue)
                                                   : shader_payload(source, record, layout, issue);
                    if (!ok) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        bool shader_root(SourceState &source,
            std::uint64_t header,
            const iw_fastfile::RecordLayout &root,
            const iw_fastfile::RecordLayout &record,
            std::span<const std::string_view> children,
            std::string_view table,
            diagnostics::Failure &failure) {
            const auto &layouts = source.shader_layouts();
            const auto &slot = layouts.record_slot;
            for (const auto index : root.read_order) {
                const auto field = children[index];
                const auto at = header + root.at(field);
                if (field == "name") {
                    if (!source.read_string(at, failure)) {
                        return false;
                    }
                } else if (field == "payload") {
                    if (!shader_payload(source, header, root, failure)) {
                        return false;
                    }
                } else if (field == table) {
                    std::uint64_t count;
                    if (!source.value(header + root.count_at(table), 4, count, failure) ||
                        !source.read_fields(at,
                            count,
                            slot.size,
                            layouts.pointer_table_alignment - 1,
                            false,
                            [&](std::uint64_t rows, diagnostics::Failure &issue) {
                        for (std::size_t i = 0; i < count; ++i) {
                            if (!shader_record(source, rows + i * slot.size + slot.at("record"), record, issue)) {
                                return false;
                            }
                        }
                        return true;
                    },
                            failure)) {
                        return false;
                    }
                } else if (!shader_record(source, at, record, failure)) {
                    return false;
                }
            }
            return true;
        }
    }

    bool read_technique_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.shader_layouts();
        const auto &layout = layouts.techset;
        const auto &slot = layouts.technique_slot;
        const auto first = layout.at("mask_0_63");
        const auto second = layout.at("mask_64_127");
        const auto table = layout.at("techniques");
        std::uint64_t first_mask, second_mask;
        if (!source.value(header + first, 8, first_mask, failure) ||
            !source.value(header + second, 8, second_mask, failure)) {
            return false;
        }
        const auto count = static_cast<std::size_t>(std::popcount(first_mask) + std::popcount(second_mask));
        if (!source.read_fields(header + table,
                count,
                slot.size,
                layouts.pointer_table_alignment - 1,
                false,
                [&](std::uint64_t pointers, diagnostics::Failure &issue) {
            for (std::size_t index = 0; index < count; ++index) {
                if (!source.read_fields(pointers + index * slot.size + slot.at("record"),
                        1,
                        layouts.technique.size,
                        layouts.technique_alignment - 1,
                        false,
                        [&](std::uint64_t record, diagnostics::Failure &child_issue) {
                    return technique(source, record, child_issue);
                },
                        issue)) {
                    return false;
                }
            }
            return true;
        },
                failure)) {
            return false;
        }
        source.describe_field(header + first, "mask_0_63");
        source.describe_field(header + second, "mask_64_127");
        source.describe_field(header + table, "techniques", "popcount(mask_0_63) + popcount(mask_64_127)");
        return true;
    }

    bool read_compute_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.shader_layouts();
        return shader_root(
            source, header, layouts.compute, layouts.compute_record, compute_shader_children, "variants", failure);
    }

    bool read_library_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.shader_layouts();
        return shader_root(
            source, header, layouts.library, layouts.library_record, library_shader_children, "records", failure);
    }
}
