#include <qcodex/localization/message.hpp>
// XModelSurfs physical fields from the frozen type7.rs loader family.
#include "zone.hpp"
#include "../../model_record.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool block(Context &c,
            View parent,
            std::size_t at,
            std::size_t size,
            bool gate,
            bool remember,
            const Child &body,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(parent, at, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(parent, at, rva, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, remember, ref, operation_failure, gate)) {
                return false;
            }
            if (gate && !ref.inline_data) {
                return true;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(size, read_1, operation_failure)) {
                return false;
            }
            const auto [allocation, recurse] = read_1;
            qcodex::asset_readers::ff25::native::fastfile::zone::View value;
            if (!c.bind_reference(ref, allocation, value, operation_failure)) {
                return false;
            }
            if (recurse && body) {
                if (!body(c, value, operation_failure)) {
                    return false;
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool shared(Context &c, View v, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.shared_buffer;
            std::uint32_t size, flags;
            if (!c.field(v, layout.at("inline_byte_count"), size, failure, 0x1e07020) ||
                !c.field(v, layout.at("flags"), flags, failure, 0x1e07020)) {
                return false;
            }
            return block(c,
                v,
                layout.at("inline_data"),
                (flags & layouts.shared_buffer_inline_mask) ? size : 0,
                true,
                true,
                {},
                failure,
                0x1e07020);
        }
        bool weight(Context &c, View v, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            for (const auto index : layouts.subdivision.read_order) {
                const auto &input = layouts.subdivision_inputs[index];
                const auto reader = layouts.subdivision_reader;
                if (!c.with_stream(layouts.subdivision_stream, [&](Context &ctx, diagnostics::Failure &issue) {
                    std::uint32_t count;
                    if (!ctx.field(v, input.count_slot, count, issue, reader)) {
                        return false;
                    }
                    return block(ctx, v, input.slot, input.bytes(count), false, false, {}, issue, reader);
                }, failure)) {
                    return false;
                }
            }
            return true;
        }
        bool weights(Context &c, View v, diagnostics::Failure &operation_failure) {
            const auto stride = c.input.model_layouts->subdivision.size;
            if (v.size % stride) {
                operation_failure = c.failure(0x1f296d0,
                    c.input.model_layouts->surface.at("subdivision"),
                    "invalid_input",
                    qcodex::localization::message("message.surfaces.weight_array_stride_differs"));
                return false;
            }
            for (std::size_t at = 0; at < v.size; at += stride) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, at, stride, read_1, operation_failure, 0x1f296d0)) {
                    return false;
                }
                if (!weight(c, read_1, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool surface(Context &c, View v, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.surface;
            constexpr std::string_view fields[] = {
                "geometry_buffer", "instance_buffer", "rigid_groups", "subdivision", "rigid_auxiliary"};
            for (const auto step : layout.read_order) {
                std::uint64_t token;
                if (!c.field(v, layout.at(fields[step]), token, failure, 0x1f296d0)) {
                    return false;
                }
            }
            std::uint8_t rigid, subdivision;
            if (!c.field(v, layout.count_at("rigid_groups"), rigid, failure, 0x1f296d0) ||
                !c.field(v, layout.count_at("subdivision"), subdivision, failure, 0x1f296d0)) {
                return false;
            }
            for (const auto step : layout.read_order) {
                const auto slot = layout.at(fields[step]);
                const auto kind = static_cast<SurfaceChild>(step);
                std::size_t bytes;
                bool gated = true;
                Child nested;
                switch (kind) {
                case SurfaceChild::geometry_buffer:
                case SurfaceChild::instance_buffer:
                    bytes = layouts.shared_buffer.size;
                    nested = shared;
                    break;
                case SurfaceChild::rigid_groups:
                    bytes = std::size_t(rigid) * layouts.rigid_group.size;
                    break;
                case SurfaceChild::subdivision:
                    bytes = std::size_t(subdivision) * layouts.subdivision.size;
                    gated = false;
                    nested = weights;
                    break;
                case SurfaceChild::rigid_auxiliary:
                    bytes = std::size_t(rigid) * layouts.rigid_auxiliary.size;
                    break;
                default:
                    return false;
                }
                if (!block(c, v, slot, bytes, gated, gated, nested, failure, 0x1f296d0)) {
                    return false;
                }
            }
            return true;
        }
        bool surfaces(Context &c, View v, diagnostics::Failure &operation_failure) {
            const auto stride = c.input.model_layouts->surface.size;
            if (v.size % stride) {
                operation_failure = c.failure(0x1f28ab0,
                    8,
                    "invalid_input",
                    qcodex::localization::message("message.surfaces.surface_array_stride_differs"));
                return false;
            }
            for (std::size_t at = 0; at < v.size; at += stride) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, at, stride, read_1, operation_failure, 0x1f28ab0)) {
                    return false;
                }
                if (!surface(c, read_1, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool walk_surfaces(Context &ctx, diagnostics::Failure &failure) {
        const auto &layouts = *ctx.input.model_layouts;
        if (!layouts.failure.code.empty()) {
            failure = layouts.failure;
            return false;
        }
        const auto &layout = layouts.surface_set;
        std::pair<View, bool> read;
        if (!ctx.read(layout.size, read, failure)) {
            return false;
        }
        const auto [header, recurse] = read;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(layout.child_stream, [&](Context &c, diagnostics::Failure &issue) {
            constexpr std::string_view fields[] = {"surfaces", "geometry_buffer", "instance_buffer"};
            for (const auto step : layout.read_order) {
                std::uint64_t token;
                if (!c.field(header, layout.at(fields[step]), token, issue, 0x1f28ab0)) {
                    return false;
                }
            }
            std::uint16_t count;
            std::size_t bytes;
            const auto count_slot = layout.count_at("surfaces");
            if (!c.field(header, count_slot, count, issue, 0x1f28ab0) ||
                !c.checked_size(count, layouts.surface.size, bytes, issue, 0x1f28ab0, count_slot)) {
                return false;
            }
            for (const auto step : layout.read_order) {
                const auto slot = layout.at(fields[step]);
                const bool array = static_cast<SurfaceSetChild>(step) == SurfaceSetChild::surfaces;
                if (!block(c,
                        header,
                        slot,
                        array ? bytes : layouts.shared_buffer.size,
                        !array,
                        !array,
                        array ? Child(surfaces) : Child(shared),
                        issue,
                        0x1f28ab0)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
