#pragma once
#include "zone.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    // Frozen variants::body_1e2d0c0 and buffer_1ed8900, shared by actual callers.
    inline bool read_variant_buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
        std::uint32_t read_1;
        if (!c.field<std::uint32_t>(v, 32, read_1, operation_failure, 0x1e2d0c0)) {
            return false;
        }
        const auto flags = read_1, mode = flags & 0xc0;
        if (mode == 0 || mode == 0x80) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            if (!array(c,
                    v,
                    8,
                    1,
                    (flags >> 5) & 0xfffffff0u,
                    false,
                    0x1e2d0c0,
                    operation_checked_value,
                    operation_failure)) {
                return false;
            }
        }
        std::uint32_t bytes;
        if (!c.field<std::uint32_t>(v, 0, bytes, operation_failure, 0x1ed8900)) {
            return false;
        }
        std::int32_t active;
        if (!c.field<std::int32_t>(v, 4, active, operation_failure, 0x1ed8900)) {
            return false;
        }
        std::uint32_t buffer_flags;
        if (!c.field<std::uint32_t>(v, 32, buffer_flags, operation_failure, 0x1ed8900)) {
            return false;
        }
        const auto read = [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> operation_checked_value;
            return array(
                c, v, 16, 1, active < 0 ? bytes : 0, false, 0x1ed8900, operation_checked_value, operation_failure);
        };
        if (active < 0 && (buffer_flags & 1)) {
            return c.with_stream(1, read, operation_failure);
        }
        return read(c, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
