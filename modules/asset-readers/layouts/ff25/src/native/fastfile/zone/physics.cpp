#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "../../model_record.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool block(Context &c,
            View v,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            std::size_t alignment = 1) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            // This VM family reports its multiplication failure before beginning the
            // reference. Keep its distinct error category, including dormant gates.
            if (stride && count > SIZE_MAX / stride) {
                operation_failure = c.failure(rva,
                    at,
                    "count-overflow",
                    qcodex::localization::message("message.particles.serialized_array_count_overflows_byte_size"));
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return array(c, v, at, count, stride, gate, rva, validation, operation_failure, child, alignment);
        }
        bool signed_block(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            std::size_t alignment = 1) {
            std::int32_t count;
            if (!c.field<std::int32_t>(v, count_at, count, operation_failure, rva)) {
                return false;
            }
            if (count < 0) {
                operation_failure = c.failure(rva,
                    count_at,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_array_count"));
                return false;
            }
            return block(c, v, at, count, stride, gate, rva, operation_failure, child, alignment);
        }
        bool unsigned_block(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            std::size_t alignment = 1) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                return false;
            }
            return block(c, v, at, read_1, stride, gate, rva, operation_failure, child, alignment);
        }
    } // namespace
    bool walk_physics_debug_data(Context &ctx, diagnostics::Failure &operation_failure) {
        // MP 01CF50C0/01CF8200、SP 01E395C0/01E3C700 均按相同顺序读取本地缓冲。
        constexpr std::uint32_t root_rva = 0x1e395c0;
        const auto &configuration = *ctx.input.model_layouts;
        if (!configuration.physics_debug_failure.code.empty()) {
            operation_failure = configuration.physics_debug_failure;
            return false;
        }
        const auto &layout = configuration.physics_debug;
        std::pair<View, bool> root_read;
        if (!ctx.read(layout.root.size, root_read, operation_failure, root_rva)) {
            return false;
        }
        const auto [root, recurse] = root_read;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(layout.root.child_stream, [&](Context &stream, diagnostics::Failure &failure) {
            View mesh;
            if (!stream.subview(root,
                    layout.root.at(iw_fastfile::physics_debug_mesh_field),
                    layout.mesh.size,
                    mesh,
                    failure,
                    root_rva)) {
                return false;
            }
            const auto child = [&](Context &row_stream, View row, diagnostics::Failure &issue) {
                constexpr std::uint32_t row_rva = 0x1e3c700;
                for (const auto step : layout.row.read_order) {
                    const auto &buffer = layout.row_buffers[step];
                    if (!unsigned_block(row_stream,
                            row,
                            buffer.slot,
                            buffer.count_offset,
                            buffer.stride,
                            false,
                            row_rva,
                            issue,
                            {},
                            buffer.alignment)) {
                        return false;
                    }
                }
                return true;
            };
            for (const auto step : layout.mesh.read_order) {
                const auto group = iw_fastfile::physics_debug_groups[step];
                if (!unsigned_block(stream,
                        mesh,
                        layout.mesh.at(group),
                        layout.mesh.count_at(group),
                        layout.row.size,
                        false,
                        root_rva,
                        failure,
                        child,
                        layout.mesh_alignment)) {
                    return false;
                }
            }
            return true;
        }, operation_failure);
    }

    bool walk_physics_asset(Context &ctx, diagnostics::Failure &failure) {
        constexpr std::uint32_t reader = 0x1e8eb70;
        const auto &profile = *ctx.input.model_layouts;
        if (!profile.physics_asset_failure.code.empty()) {
            failure = profile.physics_asset_failure;
            return false;
        }
        const auto &layout = profile.physics_asset;
        std::pair<View, bool> body;
        if (!ctx.read(layout.root.size, body, failure)) {
            return false;
        }
        const auto [root, recurse] = body;
        if (!recurse) {
            return true;
        }
        const auto read_effect = [&](Context &c, View row, diagnostics::Failure &issue) {
            const auto &array = layout.effect_array;
            const auto target = [&](Context &owner, View slot, diagnostics::Failure &detail) {
                return owner.asset_pointer(
                    slot, layout.asset_slot.at("asset"), layout.effect_target, 0x1df1a50, detail);
            };
            for (const auto step : layout.effect.read_order) {
                const auto field = iw_fastfile::physics_asset_effect_children[step];
                if (field == "effects") {
                    if (!signed_block(c,
                            row,
                            array.slot,
                            *array.count_at,
                            array.row->size,
                            false,
                            0x1e8f300,
                            issue,
                            target,
                            array.alignment)) {
                        return false;
                    }
                } else if (!c.asset_pointer(row, layout.effect.at(field), layout.effect_target, 0x1df1a50, issue)) {
                    return false;
                }
            }
            return true;
        };
        const auto read_private = [&](Context &c, View row, diagnostics::Failure &issue) {
            for (const auto step : layout.private_record.read_order) {
                const auto field = iw_fastfile::physics_asset_private_children[step];
                const auto &array = layout.private_arrays.find(field)->second;
                if (!unsigned_block(c,
                        row,
                        array.slot,
                        *array.count_at,
                        array.row->size,
                        false,
                        0x1dd80f0,
                        issue,
                        {},
                        array.alignment)) {
                    return false;
                }
            }
            return true;
        };
        return ctx.with_stream(layout.root.child_stream, [&](Context &c, diagnostics::Failure &issue) {
            for (const auto step : layout.root.read_order) {
                const auto field = iw_fastfile::physics_asset_ff25_children[step];
                const auto &array = layout.array(field);
                if (field == "payload") {
                    if (!unsigned_block(c,
                            root,
                            array.slot,
                            *array.count_at,
                            array.row->size,
                            false,
                            reader,
                            issue,
                            {},
                            array.alignment)) {
                        return false;
                    }
                } else if (field.starts_with("sfx_") || field.starts_with("vfx_")) {
                    std::int8_t count;
                    if (!c.field(root, *array.count_at, count, issue, reader)) {
                        return false;
                    }
                    if (count < 0) {
                        issue = c.failure(reader,
                            *array.count_at,
                            "invalid_input",
                            localization::message("message.particles.negative_signed_pointer_array_count"));
                        return false;
                    }
                    const bool visual = field.starts_with("vfx_");
                    if (!block(c,
                            root,
                            array.slot,
                            count,
                            array.row->size,
                            false,
                            reader,
                            issue,
                            [&](Context &owner, View slot, diagnostics::Failure &detail) {
                        return owner.asset_pointer(slot,
                            layout.asset_slot.at("asset"),
                            visual ? layout.visual_target : layout.sound_target,
                            visual ? 0x1e92f20 : 0x1e921b0,
                            detail);
                    },
                            array.alignment)) {
                        return false;
                    }
                } else if (field == "private_28") {
                    if (!block(c,
                            root,
                            array.slot,
                            1,
                            array.row->size,
                            false,
                            reader,
                            issue,
                            read_private,
                            array.alignment)) {
                        return false;
                    }
                } else if (!signed_block(c,
                               root,
                               array.slot,
                               *array.count_at,
                               array.row->size,
                               false,
                               reader,
                               issue,
                               field == "records" ? Child{read_effect} : Child{},
                               array.alignment)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
