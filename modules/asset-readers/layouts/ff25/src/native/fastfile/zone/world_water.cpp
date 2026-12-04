// Frozen readers/world_water.rs: voxel format and water visibility.
#include "zone.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool inline_data(Context &c,
            View v,
            std::size_t slot,
            std::size_t size,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &body = {}) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, true, ref, operation_failure)) {
                return false;
            }
            if (!ref.inline_data) {
                return true;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(size, read_1, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_1;
            qcodex::asset_readers::ff25::native::fastfile::zone::View target;
            if (!c.bind_reference(ref, data, target, operation_failure)) {
                return false;
            }
            if (recurse && body) {
                if (!body(c, target, operation_failure)) {
                    return false;
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool voxel_surface(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto slot : {0, 8}) {
                if (!c.asset_pointer(v, slot, 310, 0x1e203b0, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x18, 0x20, 0x28, 0x30}) {
                if (!c.asset_pointer(v, slot, 361, 0x1e1e290, operation_failure)) {
                    return false;
                }
            }
            return c.asset_pointer(v, 0x38, 373, 0x1df1400, operation_failure);
        }
        bool voxel_format(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t v_field_0xa_value;
            if (!c.field<std::uint8_t>(v, 0xa, v_field_0xa_value, operation_failure, 0x1e67c80)) {
                return false;
            }
            switch (v_field_0xa_value) {
            case 1: {
                if (!inline_data(c, v, 0x10, 16, 0x1e67c80, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                if (!inline_data(c, v, 0x10, 20, 0x1e67c80, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
                break;
            }
            }

            std::uint8_t v_field_0x18_value;
            if (!c.field<std::uint8_t>(v, 0x18, v_field_0x18_value, operation_failure, 0x1e67de0)) {
                return false;
            }
            switch (v_field_0x18_value) {
            case 1: {
                if (!inline_data(c, v, 0x20, 72, 0x1e67de0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                if (!inline_data(c, v, 0x20, 104, 0x1e67de0, operation_failure, voxel_surface)) {
                    return false;
                }

                break;
            }
            case 3: {
                if (!inline_data(c, v, 0x20, 4, 0x1e67de0, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
                break;
            }
            }

            return inline_data(c, v, 0x28, 24, 0x1e67aa0, operation_failure);
        }
        bool water_visibility(Context &c, View v, diagnostics::Failure &operation_failure) {
            const auto shift = v.size == 528 ? 8u : 0u;
            for (std::size_t slot = 0x1a0; slot <= 0x1d8; slot += 8) {
                if (!c.asset_pointer(v, slot + shift, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x1e0, 0x1e8, 0x1f0}) {
                if (!c.asset_pointer(v, slot + shift, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    } // namespace
    bool world_water_supports(std::uint32_t kind) {
        return kind == 152 || kind == 153;
    }
    bool walk_world_water(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        const auto size = c.kind == 152 ? 48u : c.alternative(WireLayout::water_vis_root528) ? 528u : 520u;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (recurse) {
            if (!c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (c.kind == 152) {
                    return voxel_format(c, v, operation_failure);
                }
                return water_visibility(c, v, operation_failure);
            }, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
