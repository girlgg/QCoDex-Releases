#include <qcodex/localization/message.hpp>
// Literal world input closure from the frozen IW FF25 vm.rs load chain.
#include "vm_arrays.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using vm::ref_array;
        enum class Width {
            U8,
            U16,
            U32,
            I16
        };
        bool width_array(Context &c,
            View v,
            Width width,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {

            std::uint64_t optional_field_token;
            if (!c.field<std::uint64_t>(v, at, optional_field_token, operation_failure, rva)) {
                return false;
            }
            if (!optional_field_token) {
                return true;
            }

            std::size_t count = 0;
            switch (width) {
            case Width::U8: {
                std::uint8_t read_3;
                if (!c.field<std::uint8_t>(v, count_at, read_3, operation_failure, rva)) {
                    return false;
                }
                count = read_3;
                break;
            }
            case Width::U16: {
                std::uint16_t read_5;
                if (!c.field<std::uint16_t>(v, count_at, read_5, operation_failure, rva)) {
                    return false;
                }
                count = read_5;
                break;
            }
            case Width::U32: {
                std::uint32_t read_7;
                if (!c.field<std::uint32_t>(v, count_at, read_7, operation_failure, rva)) {
                    return false;
                }
                count = read_7;
                break;
            }
            case Width::I16: {
                std::int16_t n;
                if (!c.field<std::int16_t>(v, count_at, n, operation_failure, rva)) {
                    return false;
                }
                if (n < 0) {
                    operation_failure = c.failure(rva,
                        count_at,
                        "invalid_input",
                        qcodex::localization::message("message.particles.negative_signed_field_array_count"));
                    return false;
                }
                count = static_cast<std::size_t>(n);
                break;
            }
            }
            return ref_array(c, v, at, count, stride, gate, rva, operation_failure, child);
        }
        bool asset_pointer(Context &c,
            View v,
            std::size_t at,
            std::uint32_t kind,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, at, kind, rva, operation_failure);
        }
        bool scriptstring_remap(Context &c, View, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.physical<std::uint32_t>(read_1, operation_failure, 0x24da830, 0)) {
                return false;
            }
            static_cast<void>(read_1);
            return true;
        }
        bool embedded_body(Context &c,
            View v,
            std::size_t at,
            std::size_t size,
            std::uint32_t rva,
            const Child &body,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, size, read_1, operation_failure, rva)) {
                return false;
            }
            return body(c, read_1, operation_failure);
        }
        bool asset_156(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1dd32e0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1dff990(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1dffaa0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e00b80(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e00ce0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e01150(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e01ca0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e0b8b0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e21d30(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e22020(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e61650(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e64dd0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e65050(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ea1b20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1eba280(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ebb180(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ebbba0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool buffer24(Context &ctx, View o, std::uint32_t rva, diagnostics::Failure &operation_failure);
        bool counted_material(Context &ctx, View o, std::uint32_t rva, diagnostics::Failure &operation_failure);
        bool item_1dffeb0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool item_1e00150(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool item_1e00350(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool item_1e00f40(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool remap_three(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool remap_two(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool resource329_item(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool asset_156(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return asset_pointer(ctx, o, 0, 156, 0x1ec64e0, operation_failure);
        }
        bool body_1dd32e0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return buffer24(ctx, o, 0x1dd32e0, operation_failure);
        }
        bool body_1dff990(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_array(ctx, o, 0x20, 1, 72, false, 0x1dff990, operation_failure, body_1dffaa0)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 0x30, 58, 0x1df1a50, operation_failure)) {
                return false;
            }

            return scriptstring_remap(ctx, o, operation_failure);
        }
        bool body_1dffaa0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint16_t a;
            if (!ctx.field<std::uint16_t>(o, 0x34, a, operation_failure, 0x1dffaa0)) {
                return false;
            }
            std::uint8_t b;
            if (!ctx.field<std::uint8_t>(o, 0x41, b, operation_failure, 0x1dffaa0)) {
                return false;
            }
            if (!ref_array(ctx, o, 0x10, a, 0x30, false, 0x1dffaa0, operation_failure, body_1ebbba0)) {
                return false;
            }

            return ref_array(ctx, o, 0x20, b, 0x0c, false, 0x1dffaa0, operation_failure, {});
        }
        bool body_1e00b80(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_array(ctx, o, 0x20, 1, 72, false, 0x1e00b80, operation_failure, body_1dffaa0)) {
                return false;
            }

            return asset_pointer(ctx, o, 0x30, 58, 0x1df1a50, operation_failure);
        }
        bool body_1e00ce0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_array(ctx, o, 0x20, 1, 72, false, 0x1e00ce0, operation_failure, body_1dffaa0)) {
                return false;
            }

            return asset_pointer(ctx, o, 0x28, 58, 0x1df1a50, operation_failure);
        }
        bool body_1e01150(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!width_array(ctx, o, Width::U32, 8, 0, 72, false, 0x1e01150, operation_failure, body_1e00b80)) {
                return false;
            }

            if (!ref_array(ctx, o, 0x10, 1, 24, false, 0x1e01150, operation_failure, body_1e01ca0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x20, 0x18, 4, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x30, 0x28, 64, false, 0x1e01150, operation_failure, body_1dff990)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x40, 0x38, 56, false, 0x1dffeb0, operation_failure, item_1dffeb0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x50, 0x48, 48, false, 0x1e00350, operation_failure, item_1e00350)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x60, 0x58, 64, false, 0x1e00f40, operation_failure, item_1e00f40)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x70, 0x68, 464, false, 0x1e00150, operation_failure, item_1e00150)) {
                return false;
            }

            if (!ref_array(ctx, o, 0x78, 1, 24, false, 0x1e01150, operation_failure, body_1e01ca0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x88, 0x80, 64, false, 0x1e01150, operation_failure, body_1e00ce0)) {
                return false;
            }

            if (!ref_array(ctx, o, 0x90, 1, 24, false, 0x1e01150, operation_failure, body_1e01ca0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0xa0, 0x98, 36, false, 0x1e01150, operation_failure, remap_two)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0xb0, 0xa8, 40, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!ref_array(ctx, o, 0xb8, 1, 24, false, 0x1e01150, operation_failure, body_1e01ca0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0xc8, 0xc0, 16, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0xd8, 0xd0, 8, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0xe0, 0xd0, 8, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!width_array(
                    ctx, o, Width::U32, 0xf0, 0xe8, 440, false, 0x1e01150, operation_failure, resource329_item)) {
                return false;
            }

            if (!ref_array(ctx, o, 0xf8, 1, 24, false, 0x1e01150, operation_failure, body_1dd32e0)) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x108, 0x100, 2, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 0x120, 0x118, 28, false, 0x1e01150, operation_failure, {})) {
                return false;
            }

            return width_array(
                ctx, o, Width::U32, 0x128, 0x130, 192, false, 0x1e01150, operation_failure, body_1e21d30);
        }
        bool body_1e01ca0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return buffer24(ctx, o, 0x1e01ca0, operation_failure);
        }
        bool body_1e0b8b0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return width_array(ctx, o, Width::U16, 8, 0, 12, false, 0x1e0b8b0, operation_failure, remap_two);
        }
        bool body_1e21d30(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!width_array(ctx, o, Width::U32, 0, 8, 40, false, 0x1e21d30, operation_failure, body_1e22020)) {
                return false;
            }

            return asset_pointer(ctx, o, 0x10, 10, 0x1dc1420, operation_failure);
        }
        bool body_1e22020(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!width_array(ctx, o, Width::U32, 0, 0x18, 32, false, 0x1e22020, operation_failure, {})) {
                return false;
            }

            if (!width_array(ctx, o, Width::U32, 8, 0x1c, 2, false, 0x1e22020, operation_failure, {})) {
                return false;
            }

            return width_array(ctx, o, Width::U32, 0x10, 0x20, 20, false, 0x1e22020, operation_failure, {});
        }
        bool body_1e61650(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [ptr, count, stride] : {
                     std::tuple{0x18, 0, 4},
                     std::tuple{0x20, 4, 8},
                     std::tuple{0x28, 8, 16},
                     std::tuple{0x30, 12, 12},
                     std::tuple{0x38, 16, 1},
                 }) {
                if (!width_array(ctx, o, Width::U32, ptr, count, stride, false, 0x1e61650, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e64dd0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!embedded_body(ctx, o, 0x10, 312, 0x1e64dd0, body_1e01150, operation_failure)) {
                    return false;
                }

                if (!embedded_body(ctx, o, 0x148, 16, 0x1e64dd0, body_1e0b8b0, operation_failure)) {
                    return false;
                }

                if (!width_array(
                        ctx, o, Width::U32, 0x160, 0x158, 4, false, 0x1e64dd0, operation_failure, scriptstring_remap)) {
                    return false;
                }

                return embedded_body(ctx, o, 0x168, 16, 0x1e64dd0, body_1e65050, operation_failure);
            }, operation_failure);
        }
        bool body_1e65050(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return width_array(ctx, o, Width::U16, 8, 0, 40, false, 0x1e65050, operation_failure, remap_three);
        }
        bool body_1ea1b20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!asset_pointer(ctx, o, 8, 2, 0x1e214d0, operation_failure)) {
                    return false;
                }

                return embedded_body(ctx, o, 0x10, 64, 0x1ea1b20, body_1e61650, operation_failure);
            }, operation_failure);
        }
        bool body_1eba280(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!asset_pointer(ctx, o, 0, 202, 0x1eba3d0, operation_failure)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 8, 207, 0x1eba630, operation_failure)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 16, 236, 0x1eba900, operation_failure)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 24, 233, 0x1ebabe0, operation_failure)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 32, 328, 0x1ebaeb0, operation_failure)) {
                return false;
            }

            return ref_array(ctx, o, 0x30, 1, 0x10, true, 0x1eba280, operation_failure, body_1ebb180);
        }
        bool body_1ebb180(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint8_t n;
            if (!ctx.field<std::uint8_t>(o, 8, n, operation_failure, 0x1ebb180)) {
                return false;
            }
            return ref_array(ctx, o, 0, n, 8, true, 0x1ebb180, operation_failure, asset_156);
        }
        bool body_1ebbba0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_array(ctx, o, 8, 1, 0x120, true, 0x1ebbba0, operation_failure, body_1eba280)) {
                return false;
            }

            if (!ref_array(ctx, o, 0x10, 1, 0x20, true, 0x1ebbba0, operation_failure, {})) {
                return false;
            }

            return asset_pointer(ctx, o, 0x20, 186, 0x1ebbd40, operation_failure);
        }
        bool buffer24(Context &ctx, View o, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            if (!width_array(ctx, o, Width::U32, 0, 0x10, 1, true, rva, operation_failure, {})) {
                return false;
            }

            return width_array(ctx, o, Width::U16, 8, 0x14, 4, true, rva, operation_failure, {});
        }
        bool counted_material(Context &ctx, View o, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return ref_array(ctx, o, 0x20, 1, 72, false, rva, operation_failure, body_1dffaa0);
        }
        bool item_1dffeb0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return counted_material(ctx, o, 0x1dffeb0, operation_failure);
        }
        bool item_1e00150(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return counted_material(ctx, o, 0x1e00150, operation_failure);
        }
        bool item_1e00350(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return counted_material(ctx, o, 0x1e00350, operation_failure);
        }
        bool item_1e00f40(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return counted_material(ctx, o, 0x1e00f40, operation_failure);
        }
        bool remap_three(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!remap_two(ctx, o, operation_failure)) {
                return false;
            }

            return scriptstring_remap(ctx, o, operation_failure);
        }
        bool remap_two(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scriptstring_remap(ctx, o, operation_failure)) {
                return false;
            }

            return scriptstring_remap(ctx, o, operation_failure);
        }
        bool resource329_item(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return asset_pointer(ctx, o, 8, 329, 0x1e021b0, operation_failure);
        }
    } // namespace
    bool vm_world_supports(std::uint32_t kind) {
        return kind == 36 || kind == 275;
    }
    bool walk_vm_world(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(c.kind == 36 ? 384 : 128, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (c.kind == 36) {
            return body_1e64dd0(c, v, operation_failure);
        }
        return body_1ea1b20(c, v, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
