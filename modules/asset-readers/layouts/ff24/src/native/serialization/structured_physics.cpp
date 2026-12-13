#include "structured_physics.hpp"
#include "structured_table_fields.hpp"
#include "source_state.hpp"
#include "../physics_library_layout.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_event_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_fx_layout.hpp>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        /** @brief presence非空时核验原生i8/i32数量；空槽不解释未消费的数量字段。 */
        bool signed_presence_count(SourceState &source,
            std::uint64_t slot,
            std::uint64_t count_at,
            std::size_t count_width,
            std::size_t &count,
            diagnostics::Failure &failure) {
            std::uint64_t present;
            if (!source.value(slot, 8, present, failure)) {
                return false;
            }
            count = 0;
            if (!present) {
                return true;
            }
            std::uint64_t raw_count;
            if (!source.value(count_at, count_width, raw_count, failure)) {
                return false;
            }
            if (raw_count & (std::uint64_t{1} << (count_width * 8 - 1))) {
                failure = {"invalid_fastfile", "FF24 physics has a negative serialized element count"};
                return false;
            }
            count = static_cast<std::size_t>(raw_count);
            return true;
        }

        /** @brief 03afeeb0/03aff3f0：计数与 presence 槽经各自结构声明读取。 */
        bool event_rows(
            SourceState &source, std::uint64_t block, bool visual, bool primary, diagnostics::Failure &failure) {
            const auto &layouts = source.physics_event_layouts();
            const auto &layout = primary ? layouts.primary : layouts.secondary;
            const auto &row = layouts.rows(visual, primary);
            const auto slot = layout.at("records");
            const auto count_at = layout.count_at("records");
            const auto alignment_mask = layouts.alignment - 1;
            if (!visual && !primary) {
                return source.read_counted_payload(block, slot, count_at, 4, row.size, alignment_mask, failure, true);
            }
            std::size_t count;
            if (!signed_presence_count(source, block + slot, block + count_at, 4, count, failure)) {
                return false;
            }
            return source.read_fields(block + slot,
                count,
                row.size,
                alignment_mask,
                true,
                [&](std::uint64_t rows, diagnostics::Failure &failure) {
                for (std::size_t index = 0; index < count; ++index) {
                    const auto element = rows + index * row.size;
                    if (primary) {
                        if (!source.read_asset(element + row.at("target"),
                                visual ? layouts.visual_target : layouts.sound_target,
                                failure)) {
                            return false;
                        }
                    } else if (!source.check_cancel(failure) ||
                        !source.read_string(element + row.at("value"), failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /** @brief 03aff150/03aff690：按原生图顺序消费两个独立的 presence 组。 */
        bool event_asset(SourceState &source, std::uint64_t header, bool visual, diagnostics::Failure &failure) {
            const auto &layouts = source.physics_event_layouts();
            const auto alignment_mask = layouts.alignment - 1;
            return source.read_fields(header + layouts.root.at("event_rules"),
                1,
                layouts.graph.size,
                alignment_mask,
                true,
                [&](std::uint64_t graph, diagnostics::Failure &failure) {
                for (const auto step : layouts.graph.read_order) {
                    const bool primary = step == 0;
                    const auto &block = primary ? layouts.primary : layouts.secondary;
                    const auto slot = layouts.graph.at(iw_fastfile::event_graph_children[step]);
                    if (!source.read_fields(graph + slot,
                            1,
                            block.size,
                            alignment_mask,
                            true,
                            [&](std::uint64_t group, diagnostics::Failure &failure) {
                        return event_rows(source, group, visual, primary, failure);
                    },
                            failure)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        /// @brief 03aff060/03aff5a0：外层是 presence，行内引用继续按已声明的原生类型绑定。
        bool asset_array(SourceState &source,
            std::uint64_t owner,
            const iw_fastfile::PhysicsAssetArrayLayout &array,
            std::size_t count,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            const auto &row = *array.row;
            return source.read_fields(owner + array.slot,
                count,
                row.size,
                array.alignment - 1,
                true,
                [&](std::uint64_t pointers, diagnostics::Failure &issue) {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!source.read_asset(pointers + index * row.size + row.at("asset"), kind, issue)) {
                        return false;
                    }
                }
                return true;
            },
                failure);
        }

        bool asset_effects(SourceState &source, std::uint64_t record, diagnostics::Failure &failure) {
            const auto &layout = source.physics_asset_layouts();
            const auto &array = layout.effect_array;
            for (const auto step : layout.effect.read_order) {
                const auto field = iw_fastfile::physics_asset_effect_children[step];
                if (field == "effects") {
                    std::size_t count;
                    if (!signed_presence_count(
                            source, record + array.slot, record + *array.count_at, 4, count, failure) ||
                        !asset_array(source, record, array, count, layout.effect_target, failure)) {
                        return false;
                    }
                } else if (!source.read_asset(record + layout.effect.at(field), layout.effect_target, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool debug_buffer(SourceState &source,
            std::uint64_t record,
            const iw_fastfile::PhysicsDebugBuffer &layout,
            diagnostics::Failure &failure) {
            return source.read_counted_payload(
                record, layout.slot, layout.count_offset, 4, layout.stride, layout.alignment - 1, failure);
        }

        /// @brief 03aff730 读取根内表，再按声明的顺序消费各组 presence 数组。
        bool debug_tables(SourceState &source, std::uint64_t tables, diagnostics::Failure &failure) {
            const auto &layouts = source.physics_debug_layouts();
            for (const auto step : layouts.mesh.read_order) {
                const auto group = iw_fastfile::physics_debug_groups[step];
                std::uint64_t count;
                if (!source.value(tables + layouts.mesh.count_at(group), 4, count, failure) ||
                    !source.read_fields(tables + layouts.mesh.at(group),
                        count,
                        layouts.row.size,
                        layouts.mesh_alignment - 1,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &issue) {
                    for (std::size_t index = 0; index < count; ++index) {
                        const auto record = rows + index * layouts.row.size;
                        for (const auto row_step : layouts.row.read_order) {
                            if (!debug_buffer(source, record, layouts.row_buffers[row_step], issue)) {
                                return false;
                            }
                        }
                    }
                    return true;
                },
                        failure)) {
                    return false;
                }
            }
            return true;
        }
    }

    bool read_physics_library(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layout = source.physics_library_layout();
        return source.read_counted_payload(header,
            layout.root.at("payload"),
            layout.root.count_at("payload"),
            4,
            1,
            layout.payload_alignment - 1,
            failure);
    }

    bool read_physics_sfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return event_asset(source, header, false, failure);
    }

    bool read_physics_vfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        return event_asset(source, header, true, failure);
    }

    bool read_physics_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layout = source.physics_asset_layouts();
        for (const auto step : layout.root.read_order) {
            const auto field = iw_fastfile::physics_asset_ff24_children[step];
            const auto &array = layout.array(field);
            const auto offset = header + array.slot;
            if (field == "payload" || field == "array_28" || field == "array_30") {
                if (!source.read_counted_payload(header,
                        array.slot,
                        *array.count_at,
                        4,
                        array.row->size,
                        array.alignment - 1,
                        failure,
                        field != "payload")) {
                    return false;
                }
            } else if (field == "records") {
                std::size_t count;
                if (!signed_presence_count(source, offset, header + *array.count_at, 4, count, failure) ||
                    !source.read_fields(offset,
                        count,
                        array.row->size,
                        array.alignment - 1,
                        true,
                        [&](std::uint64_t rows, diagnostics::Failure &issue) {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!asset_effects(source, rows + index * array.row->size, issue)) {
                            return false;
                        }
                    }
                    return true;
                },
                        failure)) {
                    return false;
                }
            } else {
                const auto kind = field.starts_with("vfx_") ? layout.visual_target : layout.sound_target;
                std::size_t count;
                if (!signed_presence_count(source, offset, header + *array.count_at, 1, count, failure) ||
                    !asset_array(source, header, array, count, kind, failure)) {
                    return false;
                }
            }
        }
        return true;
    }

    bool read_physics_pipeline(SourceState &source, std::uint64_t, diagnostics::Failure &failure) {
        return source.check_cancel(failure);
    }

    bool read_physics_shape(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.physics_fx_layouts();
        const auto &layout = layouts.shape;
        for (const auto step : layout.read_order) {
            const auto field = iw_fastfile::physics_shape_children[step];
            const auto slot = layout.at(field);
            const bool loaded = field == "tag0_payload"
                ? source.read_counted_payload(
                      header, slot, layout.count_at(field), 4, 1, layouts.payload_alignment - 1, failure)
                : source.read_asset(header + slot, layouts.sound_target, failure);
            if (!loaded) {
                return false;
            }
        }
        return true;
    }

    bool read_physics_debug_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.physics_debug_layouts();
        for (const auto step : layouts.root.read_order) {
            const bool loaded = step == 0
                ? debug_tables(source, header + layouts.root.at(iw_fastfile::physics_debug_mesh_field), failure)
                : debug_buffer(source, header, layouts.sample_buffers[step - 1], failure);
            if (!loaded) {
                return false;
            }
        }
        return true;
    }

    bool read_ragdoll_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure) {
        const auto &layouts = source.physics_asset_layouts();
        const auto &ragdoll = layouts.ragdoll;
        for (const auto step : ragdoll.root.read_order) {
            const auto child = iw_fastfile::ragdoll_ff24_children[step];
            if (child == "bone_data") {
                if (!table_fields::counted_bytes(source,
                        header,
                        ragdoll.root.at(child),
                        ragdoll.root.count_at(child),
                        1,
                        ragdoll.bone_stride,
                        0,
                        true,
                        false,
                        failure)) {
                    return false;
                }
            } else if (!source.read_asset(
                           header + ragdoll.root.at(child), layouts.model_collision.physics_kind, failure)) {
                return false;
            }
        }
        return true;
    }
}
