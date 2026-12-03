#include <qcodex/localization/message.hpp>
// XModelSurfs physical fields from the frozen type7.rs loader family.
#include "zone.hpp"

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
        bool shared(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1e07020)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 12, read_2, operation_failure, 0x1e07020)) {
                return false;
            }
            const auto size = read_1, flags = read_2;
            return block(c, v, 0, (flags & 0x80000000u) ? size : 0, true, true, {}, operation_failure, 0x1e07020);
        }
        bool weight(Context &c, View v, diagnostics::Failure &operation_failure) {
            const std::pair<std::size_t, std::size_t> fields[] = {
                {0x48, 0x20}, {0x50, 0x24}, {0x58, 0x38}, {0x60, 0x40}};
            for (std::size_t n = 0; n < 4; ++n) {
                if (!c.with_stream(14, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    std::uint32_t count;
                    if (!ctx.field<std::uint32_t>(v, fields[n].second, count, operation_failure, 0x1f293b0)) {
                        return false;
                    }
                    // The second native count doubles in u32 before widening; the others
                    // discard their low two bits rather than rounding the size upward.
                    const std::size_t bytes = n == 1 ? static_cast<std::size_t>(count * 2u) * 4 : count & 0xfffffffcu;
                    return block(ctx, v, fields[n].first, bytes, false, false, {}, operation_failure, 0x1f293b0);
                }, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool weights(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (v.size % 120) {
                operation_failure = c.failure(0x1f296d0,
                    0x98,
                    "invalid_input",
                    qcodex::localization::message("message.surfaces.weight_array_stride_differs"));
                return false;
            }
            for (std::size_t at = 0; at < v.size; at += 120) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, at, 120, read_1, operation_failure, 0x1f296d0)) {
                    return false;
                }
                if (!weight(c, read_1, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool surface(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0x80, 0x88, 0x90, 0x98, 0xd8}) {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, 0x1f296d0)) {
                    return false;
                }
                static_cast<void>(read_1);
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 12, read_2, operation_failure, 0x1f296d0)) {
                return false;
            }
            std::uint8_t read_3;
            if (!c.field<std::uint8_t>(v, 13, read_3, operation_failure, 0x1f296d0)) {
                return false;
            }
            const auto rigid = read_2, count = read_3;
            if (!block(c, v, 0x80, 24, true, true, shared, operation_failure, 0x1f296d0)) {
                return false;
            }

            if (!block(c, v, 0x88, 24, true, true, shared, operation_failure, 0x1f296d0)) {
                return false;
            }

            if (!block(
                    c, v, 0x90, static_cast<std::size_t>(rigid) * 16, true, true, {}, operation_failure, 0x1f296d0)) {
                return false;
            }

            if (!block(c,
                    v,
                    0x98,
                    static_cast<std::size_t>(count) * 120,
                    false,
                    false,
                    weights,
                    operation_failure,
                    0x1f296d0)) {
                return false;
            }

            return block(
                c, v, 0xd8, static_cast<std::size_t>(rigid) * 12, true, true, {}, operation_failure, 0x1f296d0);
        }
        bool surfaces(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (v.size % 240) {
                operation_failure = c.failure(0x1f28ab0,
                    8,
                    "invalid_input",
                    qcodex::localization::message("message.surfaces.surface_array_stride_differs"));
                return false;
            }
            for (std::size_t at = 0; at < v.size; at += 240) {
                if (!c.check(operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, at, 240, read_1, operation_failure, 0x1f28ab0)) {
                    return false;
                }
                if (!surface(c, read_1, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
    } // namespace
    bool walk_surfaces(Context &ctx, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(72, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            for (const auto at : {8, 16, 24}) {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(header, at, read_1, operation_failure, 0x1f28ab0)) {
                    return false;
                }
                static_cast<void>(read_1);
            }
            std::uint16_t count;
            if (!c.field<std::uint16_t>(header, 32, count, operation_failure, 0x1f28ab0)) {
                return false;
            }
            std::size_t bytes;
            if (!c.checked_size(count, 240, bytes, operation_failure, 0x1f28ab0, 32)) {
                return false;
            }
            if (!block(c, header, 8, bytes, false, false, surfaces, operation_failure, 0x1f28ab0)) {
                return false;
            }

            if (!block(c, header, 16, 24, true, true, shared, operation_failure, 0x1f28ab0)) {
                return false;
            }

            return block(c, header, 24, 24, true, true, shared, operation_failure, 0x1f28ab0);
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
