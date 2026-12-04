#include <qcodex/localization/message.hpp>
// Frozen IW FF25 readers/world.rs: serialized world and dependencies.
#include "field_arrays.hpp"
#include "variant_buffers.hpp"
#include "auxiliary.hpp"
#include "weapons.hpp"
#include <bit>
#include <format>
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using field_arrays::Count;
        using field_arrays::field_array;
        bool scoped_array(Context &c,
            std::uint32_t stream,
            View v,
            std::size_t slot,
            Count count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &body = {}) {
            return c.with_stream(stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return field_array(c, v, slot, count, stride, gate, rva, operation_failure, body);
            }, operation_failure);
        }
        bool embedded(Context &c,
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
        bool text(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return string_field(c, v, at, rva, operation_failure);
        }
        bool shared64(Context &c, View v, diagnostics::Failure &operation_failure) {
            c.buffer_descriptors.push_back({64, 16, 0});
            struct Restore {
                Context &c;
                ~Restore() {
                    c.buffer_descriptors.pop_back();
                }
            } restore{c};
            return read_buffer(c, v, operation_failure);
        }
        bool water_grid_count(
            Context &c, View v, std::int32_t &operation_output, diagnostics::Failure &operation_failure) {
            std::int32_t read_1;
            if (!c.field<std::int32_t>(v, 0x40, read_1, operation_failure, 0x1e3ee00)) {
                return false;
            }
            std::int32_t read_2;
            if (!c.field<std::int32_t>(v, 0x3c, read_2, operation_failure, 0x1e3ee00)) {
                return false;
            }
            const auto a = static_cast<std::uint32_t>(read_1), b = static_cast<std::uint32_t>(read_2);
            operation_output = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a * b + std::uint32_t{1}));
            return true;
        }
        bool image(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool material(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool model(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool image4(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool image2(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e41b20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e45d20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e45f20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e39930_row(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e39930(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e446d0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2e160(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2d910(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e383c0_row(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e383c0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e43ab0_row(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e43ab0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool ushort_words(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3dde0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e44160(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3af80(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3cf20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e483f0_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e483f0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2c670(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e431c0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e37df0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e377f0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e43880(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e42de0_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e42de0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e41570(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure);
        bool body_1e402c0_model_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e402c0_model_image(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e402c0_density(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e402c0(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure);
        bool body_1e48cc0_light(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e48cc0(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure);
        bool body_1e2b020(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e429f0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e34920(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e36460(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e42350_image_row(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e42350(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3ead0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3ee00(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ef7fc0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ef7c90(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e4b7a0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f0b3c0_state(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f0b3c0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e5d040(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f085c0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f09d20_weather(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f09d20_vfx(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f09d20(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool script_string(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f097a0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1f0c2e0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e13e10(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ecf780(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e14450(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool surface_fx_row(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1edf1e0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool image(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 14, 0x1dc1680, operation_failure);
        }
        bool material(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 10, 0x1dc1420, operation_failure);
        }
        bool model(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 8, 0x1ddf480, operation_failure);
        }
        bool image4(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8, 16, 24}) {
                if (!ctx.asset_pointer(o, at, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool image2(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(o, 0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(o, 8, 14, 0x1dc1680, operation_failure);
        }
        bool body_1e41b20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count, stride] : {
                     std::tuple{0x10, 4, 64},
                     std::tuple{0x18, 8, 4},
                     std::tuple{0x20, 12, 4},
                     std::tuple{0x28, 4, 16},
                     std::tuple{0x38, 0x30, 2},
                     std::tuple{0x48, 0x40, 2},
                     std::tuple{0x58, 0x50, 2},
                     std::tuple{0x68, 0x60, 2},
                 }) {
                if (!field_array(ctx, o, slot, Count::U32(count), stride, false, 0x1e41b20, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e45d20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scoped_array(ctx, 3, o, 0x20, Count::U32(8), 4, false, 0x1e45d20, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 3, o, 0x28, Count::U32(12), 4, false, 0x1e45d20, operation_failure, {});
        }
        bool body_1e45f20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [stream, slot, count, stride, gate] : {
                     std::tuple{3, 0x58, 0x14, 60, false},
                     std::tuple{3, 0x68, 0, 4, false},
                     std::tuple{5, 0x78, 0, 40, true},
                     std::tuple{5, 0x88, 0, 24, true},
                     std::tuple{3, 0x98, 0, 2, false},
                 }) {
                if (!scoped_array(
                        ctx, stream, o, slot, Count::U32(count), stride, gate, 0x1e45f20, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 3, o, 0xa0, Count::U32(12), 8, false, 0x1e45f20, operation_failure, material)) {
                return false;
            }

            for (const auto [stream, slot, count, stride] :
                {std::tuple{3, 0xb0, 0x10, 1}, std::tuple{3, 0xc8, 8, 16}, std::tuple{4, 0xc0, 8, 128}}) {
                if (!scoped_array(
                        ctx, stream, o, slot, Count::U32(count), stride, false, 0x1e45f20, operation_failure, {})) {
                    return false;
                }
            }
            if (!embedded(ctx, o, 0xf0, 0x30, 0x1e45f20, body_1e45d20, operation_failure)) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0x128, Count::U32(0x124), 32, false, 0x1e45f20, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0x130, Count::U32(0x120), 40, false, 0x1e45f20, operation_failure, shared64)) {
                return false;
            }

            for (const auto [stream, slot, count, stride, gate] : {
                     std::tuple{5, 0x140, 0x138, 40, true},
                     std::tuple{3, 0x150, 0x14c, 16, false},
                     std::tuple{3, 0x158, 0x138, 4, false},
                     std::tuple{3, 0x168, 12, 4, false},
                     std::tuple{4, 0x170, 0x164, 16, false},
                 }) {
                if (!scoped_array(
                        ctx, stream, o, slot, Count::U32(count), stride, gate, 0x1e45f20, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e39930_row(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return embedded(ctx, o, 0x20, 40, 0x1e39930, read_variant_buffer, operation_failure);
        }
        bool body_1e39930(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(
                    ctx, o, 0x20, Count::U16(0x18), 72, true, 0x1e39930, operation_failure, body_1e39930_row)) {
                std::uint16_t count = 0;
                diagnostics::Failure count_failure;
                if (ctx.field<std::uint16_t>(o, 0x18, count, count_failure, 0x1e39930)) {
                    operation_failure.message += std::format(" [World draw buffers={}, stride=72]", count);
                }
                return false;
            }
            return true;
        }
        bool body_1e446d0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            // The two serialized draw declarations differ in both fixed storage and
            // table strides. The enclosing world's verified extent selects the view.
            const bool expanded = o.size == 0x59b8;
            const auto tail = [&](int at) {
                return expanded ? at + 0x200 : at;
            };
            if (!scoped_array(ctx, 3, o, 0x88, Count::U32(0), 4, false, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0x90, Count::U32(4), 16, false, 0x1e446d0, operation_failure, model)) {
                return false;
            }

            if (!scoped_array(ctx, 5, o, 0x98, Count::U32(0x10), 12, false, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 5, o, 0xa0, Count::U32(8), 24, true, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(o, 8, read_1, operation_failure, 0x1e446d0)) {
                return false;
            }
            const auto bytes =
                static_cast<std::uint32_t>((static_cast<std::uint64_t>(read_1) + 31) >> 3) & ~std::uint32_t{3};
            if (!scoped_array(ctx, 3, o, 0xa8, Count::Fixed(bytes), 1, false, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0xc0, Count::U32(12), 1, false, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0xc8, Count::U32(8), 24, false, 0x1e446d0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0xd0, Count::U32(0x28), 8, false, 0x1e446d0, operation_failure, material)) {
                return false;
            }

            for (const auto [stream, slot, count, stride, gate] : {
                     std::tuple{4, 0xe8, 12, 4, false},
                     std::tuple{4, 0xf8, 0x30, 4, false},
                     std::tuple{4, 0x108, 0x34, 2, false},
                     std::tuple{4, 0x128, 12, 24, false},
                     std::tuple{4, 0x138, 0x24, 10, false},
                     std::tuple{4, 0x148, 0, 32, true},
                     std::tuple{4, 0x158, 0x10, 8, false},
                     std::tuple{4, 0x168, 0x18, 8, false},
                     std::tuple{4, 0x178, 0x18, 12, false},
                     std::tuple{4, 0x188, 0x1c, expanded ? 32 : 28, false},
                     std::tuple{5, 0x1a8, 4, 0x94, true},
                     std::tuple{5, expanded ? 0x5990 : 0x5788, 0x48, 0xa4, true},
                     std::tuple{5, expanded ? 0x59a0 : 0x5798, 0x4c, 4, true},
                     std::tuple{5, 0x1b8, 0, 8, true},
                     std::tuple{5, 0x1c8, 0x2c, 1, true},
                     std::tuple{4, 0x1e0, 0, 4, false},
                 }) {
                if (!scoped_array(
                        ctx, stream, o, slot, Count::U32(count), stride, gate, 0x1e446d0, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx,
                    4,
                    o,
                    0x1f0,
                    Count::Fixed(1),
                    expanded ? 0x5720 : 0x5520,
                    true,
                    0x1e446d0,
                    operation_failure,
                    {})) {
                return false;
            }

            for (const auto [stream, slot, count, stride, gate] : {
                     std::tuple{4, 0x5720, 0x38, 20, true},
                     std::tuple{4, 0x5730, 0x3c, 24, true},
                     std::tuple{4, 0x5740, 0x40, 88, true},
                     std::tuple{5, 0x5750, 0x38, 24, true},
                     std::tuple{3, 0x5760, 0x50, 12, false},
                     std::tuple{3, 0x5768, 0x58, 12, false},
                     std::tuple{4, 0x5778, 0x5770, 96, true},
                 }) {
                if (!scoped_array(ctx,
                        stream,
                        o,
                        tail(slot),
                        Count::U32(count == 0x5770 ? tail(count) : count),
                        stride,
                        gate,
                        0x1e446d0,
                        operation_failure,
                        {})) {
                    return false;
                }
            }
            const auto draw_cursor = ctx.cursor;
            if (!field_array(ctx,
                    o,
                    expanded ? 0x59b0 : 0x57a8,
                    Count::U32(expanded ? 0x59ac : 0x57a4),
                    40,
                    false,
                    0x1e446d0,
                    operation_failure,
                    body_1e39930)) {
                operation_failure.message +=
                    std::format(" [World draw table start=0x{:x}, layout=0x{:x}]", draw_cursor, o.size);
                return false;
            }
            return true;
        }
        bool body_1e2e160(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [slot, stride] :
                {std::tuple{0x10, 4}, std::tuple{0x18, 4}, std::tuple{0x20, 2}, std::tuple{0x28, 2}}) {
                if (!field_array(ctx, o, slot, Count::U32(0), stride, false, 0x1e2e160, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 13, o, 0x30, Count::U32(4), 2, false, 0x1e2e160, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 13, o, 0x38, Count::U32(8), 8, false, 0x1e2e160, operation_failure, {})) {
                return false;
            }

            return field_array(ctx, o, 0x48, Count::U32(0), 24, false, 0x1e2e160, operation_failure, {});
        }
        bool body_1e2d910(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count, stride] : {
                     std::tuple{0, 0x28, 32},
                     std::tuple{8, 0x2c, 28},
                     std::tuple{16, 0x30, 4},
                     std::tuple{24, 0x34, 32},
                     std::tuple{32, 0x38, 4},
                 }) {
                if (!field_array(ctx, o, slot, Count::U32(count), stride, false, 0x1e2d910, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e383c0_row(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return embedded(ctx, o, 0x60, 40, 0x1e383c0, read_variant_buffer, operation_failure);
        }
        bool body_1e383c0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 8, 16, 24, 32, 40, 0x178, 0x180, 0x188}) {
                if (!ctx.asset_pointer(o, at, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 3, o, 0x198, Count::U32(0x190), 16, false, 0x1e383c0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0x1a8, Count::U32(0x1a4), 24, false, 0x1e383c0, operation_failure, {})) {
                return false;
            }

            return field_array(
                ctx, o, 0x1c0, Count::U32(0x1b8), 144, false, 0x1e383c0, operation_failure, body_1e383c0_row);
        }
        bool body_1e43ab0_row(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return embedded(ctx, o, 0x48, 40, 0x1e43ab0, read_variant_buffer, operation_failure);
        }
        bool body_1e43ab0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool expanded = o.size == 0x238;
            if (!embedded(ctx, o, 0, expanded ? 72 : 64, 0x1e43ab0, body_1e2d910, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, expanded ? 0x48 : 0x40, 0x1c8, 0x1e43ab0, body_1e383c0, operation_failure)) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    expanded ? 0x218 : 0x210,
                    Count::I32(expanded ? 0x210 : 0x208),
                    64,
                    false,
                    0x1e43ab0,
                    operation_failure,
                    {})) {
                return false;
            }

            return field_array(ctx,
                o,
                expanded ? 0x230 : 0x228,
                Count::I32(expanded ? 0x228 : 0x220),
                expanded ? 128 : 120,
                false,
                0x1e43ab0,
                operation_failure,
                body_1e43ab0_row);
        }
        bool ushort_words(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 8, Count::U16(0), 4, false, 0x1e391f0, operation_failure, {});
        }
        bool body_1e3dde0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 8, Count::U16(0), 4, false, 0x1e3dde0, operation_failure, {});
        }
        bool body_1e44160(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scoped_array(ctx, 3, o, 0, Count::U32(0x54), 8, false, 0x1e44160, operation_failure, image)) {
                return false;
            }

            for (const auto [slot, count, stride] : {std::tuple{8, 0x40, 52},
                     std::tuple{16, 0x4c, 28},
                     std::tuple{24, 0x4c, 40},
                     std::tuple{40, 0x50, 2}}) {
                if (!scoped_array(
                        ctx, 3, o, slot, Count::U32(count), stride, false, 0x1e44160, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 3, o, 32, Count::U32(0x58), 8, false, 0x1e44160, operation_failure, image)) {
                return false;
            }

            if (!field_array(ctx, o, 0x30, Count::U32(0x5c), 16, false, 0x1e44160, operation_failure, ushort_words)) {
                return false;
            }

            std::uint32_t read_1;
            // SP455 1DDED40 的 +0x60 计数属于 0xc538 World，不再另选旧的 +0x40 配方。
            const bool expanded =
                ctx.wire_layout_choices.test(static_cast<std::size_t>(WireLayout::world_rootbeb0)) ||
                ctx.alternative(WireLayout::world_rootc538) || ctx.alternative(WireLayout::world_draw);
            if (!ctx.field<std::uint32_t>(o, expanded ? 0x60 : 0x40, read_1, operation_failure, 0x1e44160)) {
                return false;
            }
            const auto n = static_cast<std::uint32_t>(read_1 * std::uint32_t{4});
            return scoped_array(ctx, 4, o, 0x38, Count::Fixed(n), 36, false, 0x1e44160, operation_failure, {});
        }
        bool body_1e3af80(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scoped_array(ctx, 3, o, 0, Count::U32(0x20), 4, false, 0x1e3af80, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 8, Count::I32(0x20), 1, false, 0x1e3af80, operation_failure, {})) {
                return false;
            }

            for (const auto [slot, count, stride] :
                {std::tuple{16, 0x24, 4}, std::tuple{24, 0x28, 20}, std::tuple{48, 0x2c, 4}}) {
                if (!scoped_array(
                        ctx, 3, o, slot, Count::U32(count), stride, false, 0x1e3af80, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e3cf20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool current = o.size == 0x10f8;
            const auto rva = current ? 0x1eaa6c0 : 0x1e3cf20;
            const auto groups = current ? Count::U32(0x10f0) : Count::U16(0x10d0);
            if (!field_array(ctx, o, 0, groups, 4, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 8, groups, current ? 4 : 2, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    16,
                    current ? Count::U32(0x10f4) : Count::U16(0x10d2),
                    24,
                    false,
                    rva,
                    operation_failure,
                    {})) {
                return false;
            }

            if (!field_array(ctx, o, 24, Count::U32(32), 4, false, rva, operation_failure, {})) {
                return false;
            }

            if (current) {
                if (!field_array(ctx, o, 40, Count::U32(48), 4, false, rva, operation_failure, {})) {
                    return false;
                }
            }
            if (!field_array(
                    ctx, o, current ? 64 : 48, Count::U64(current ? 56 : 40), 24, false, rva, operation_failure, {})) {
                return false;
            }

            for (std::size_t at = current ? 0x50 : 0x40; at < (current ? 0x10d0 : 0x10c0); at += 16) {
                if (!field_array(ctx,
                        o,
                        at,
                        current ? Count::U32(at - 8) : Count::U16(at - 8),
                        current ? 4 : 2,
                        false,
                        rva,
                        operation_failure,
                        {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e483f0_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 187, 0x1e3d2e0, operation_failure);
        }
        bool body_1e483f0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 0, Count::U32(0x1c), 32, false, 0x1e483f0, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, 8, Count::U32(0x18), 8, false, 0x1e483f0, operation_failure, body_1e483f0_pointer)) {
                return false;
            }

            return auxiliary::variant_body(
                ctx, o, 16, 0x10d8, 0x10f8, WireLayout::world_cluster, 0x1eb6250, body_1e3cf20, operation_failure);
        }
        bool body_1e2c670(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 0, Count::I32(8), 1, false, 0x1e2c670, operation_failure, {});
        }
        bool body_1e431c0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 0, Count::Fixed(1), 16, false, 0x1e431c0, operation_failure, body_1e2c670)) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 8, Count::U32(24), 4, false, 0x1e431c0, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 3, o, 16, Count::U32(28), 4, false, 0x1e431c0, operation_failure, {});
        }
        bool body_1e37df0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 8, Count::U32(16), 4, false, 0x1e37df0, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 24, Count::U32(32), 4, false, 0x1e37df0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 40, Count::U32(0), 32, false, 0x1e37df0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 4, o, 48, Count::U32(0), 40, false, 0x1e37df0, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 4, o, 56, Count::U16(4), 0xfc0, false, 0x1e37df0, operation_failure, {});
        }
        bool body_1e377f0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 8, Count::U32(0), 72, false, 0x1e377f0, operation_failure, image4);
        }
        /** @brief 读取已核验 C528 World 的 72 字节行及末端四个图像引用。
         * @note 仅由 compact World 主体调用；保留每行完整 View 和原图像指针绑定，
         *       不把行首索引、标志或数值字段解释成图像引用。
         */
        bool compact_world_image_rows(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx,
                o,
                8,
                Count::U32(0),
                72,
                false,
                0x1cb5690,
                operation_failure,
                [](Context &ctx, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {40, 48, 56, 64}) {
                    if (!ctx.asset_pointer(row, at, 14, 0x1c38880, operation_failure)) {
                        return false;
                    }
                }
                return true;
            });
        }
        /** @brief MP 01ce4181–01ce41db 按 64 字节读取，图像引用在每行末四个槽。 */
        bool world_image_rows64(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx,
                o,
                8,
                Count::U32(0),
                64,
                false,
                0x1ce4181,
                operation_failure,
                [](Context &ctx, View row, diagnostics::Failure &operation_failure) -> bool {
                View images;
                return ctx.subview(row, 32, 32, images, operation_failure, 0x1ce4181) &&
                    image4(ctx, images, operation_failure);
            });
        }
        bool body_1e43880(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count, stride] :
                {std::tuple{16, 0, 20}, std::tuple{24, 4, 16}, std::tuple{32, 8, 128}}) {
                if (!field_array(ctx, o, slot, Count::U32(count), stride, false, 0x1e43880, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e42de0_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 126, 0x1e14d40, operation_failure);
        }
        bool body_1e42de0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scoped_array(ctx, 3, o, 16, Count::U32(0), 8, false, 0x1e42de0, operation_failure, material)) {
                return false;
            }

            if (!scoped_array(
                    ctx, 3, o, 24, Count::U32(4), 8, false, 0x1e42de0, operation_failure, body_1e42de0_pointer)) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 32, Count::U32(8), 8, false, 0x1e42de0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 4, o, 40, Count::U32(0), 4, false, 0x1e42de0, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 4, o, 48, Count::U32(4), 4, false, 0x1e42de0, operation_failure, {});
        }
        bool body_1e41570(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure) {
            return field_array(ctx,
                o,
                8,
                Count::U16(4),
                16,
                false,
                current ? 0x1eaf080 : 0x1e41570,
                operation_failure,
                [current](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return field_array(c,
                    row,
                    8,
                    Count::U16(2),
                    40,
                    false,
                    current ? 0x1eaf290 : 0x1e41770,
                    operation_failure,
                    [current](Context &c, View pair, diagnostics::Failure &operation_failure) -> bool {
                    if (current) {
                        // Native 1eaf290 preserves the 40-byte row but moves
                        // its two image references past the leading values.
                        if (!c.asset_pointer(pair, 24, 14, 0x1e29540, operation_failure)) {
                            return false;
                        }

                        if (!c.asset_pointer(pair, 32, 14, 0x1e29540, operation_failure)) {
                            return false;
                        }

                    } else if (!image2(c, pair, operation_failure)) {
                        return false;
                    }

                    return true;
                });
            });
        }
        bool body_1e402c0_model_pointer(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 256, 0x1e3f960, operation_failure);
        }
        bool body_1e402c0_model_image(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!body_1e402c0_model_pointer(ctx, o, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(o, 24, 14, 0x1dc1680, operation_failure);
        }
        bool body_1e402c0_density(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 392, 0x1e3ff90, operation_failure);
        }
        bool body_1e402c0(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(o, 8, 257, 0x1e40ca0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 16, 256, 0x1e3f960, operation_failure)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 24, Count::Fixed(1), 40, false, 0x1e402c0, operation_failure, body_1e402c0_model_image)) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    40,
                    Count::U16(32),
                    current ? 176 : 64,
                    true,
                    current ? 0x1eadd70 : 0x1e402c0,
                    operation_failure,
                    {})) {
                return false;
            }

            if (!scoped_array(ctx, 13, o, 48, Count::U16(32), 60, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 56, Count::U16(32), 1, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 64, Count::U16(32), 16, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, 72, Count::U16(32), 8, true, 0x1e402c0, operation_failure, body_1e402c0_model_pointer)) {
                return false;
            }

            if (!field_array(ctx, o, 80, Count::U16(32), 2, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 96, Count::U32(88), 16, true, 0x1e402c0, operation_failure, image)) {
                return false;
            }

            if (!field_array(ctx, o, 112, Count::U32(104), 16, true, 0x1e402c0, operation_failure, image)) {
                return false;
            }

            if (!field_array(ctx, o, 128, Count::U16(32), 2, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, 136, Count::U16(120), 40, false, 0x1e402c0, operation_failure, body_1e402c0_model_image)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 144, Count::U16(34), 72, true, 0x1e402c0, operation_failure, body_1e402c0_model_pointer)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 160, Count::U16(156), 56, true, 0x1e402c0, operation_failure, body_1e402c0_density)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 168, Count::Fixed(1), 24, false, 0x1e402c0, operation_failure, auxiliary::body_1e01ca0)) {
                return false;
            }

            if (!field_array(ctx, o, 184, Count::U16(178), 48, true, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 11, o, 192, Count::U16(178), 4, false, 0x1e402c0, operation_failure, {})) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0xc8, 129, 0x1e41040, operation_failure)) {
                return false;
            }

            // MP 01cede66–01cedf33 在同一个 +0xc8 引用之后读取额外列表。最后两槽随之后移。
            const bool expanded_row = o.size == 240;
            if (expanded_row &&
                !field_array(ctx,
                    o,
                    0xd8,
                    Count::U8(0xd0),
                    8,
                    false,
                    0x1ceded9,
                    operation_failure,
                    [](Context &ctx, View row, diagnostics::Failure &operation_failure) -> bool {
                return ctx.asset_pointer(row, 0, 129, 0x1cee330, operation_failure);
            })) {
                return false;
            }
            const std::size_t tail = expanded_row ? 0x10 : 0;
            return ctx.asset_pointer(o, 0xd0 + tail, 140, 0x1e412a0, operation_failure) &&
                ctx.asset_pointer(o, 0xd8 + tail, 140, 0x1e412a0, operation_failure);
        }
        bool body_1e48cc0_light(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 146, 0x1e5cde0, operation_failure);
        }
        bool body_1e48cc0(Context &ctx, View o, bool current, diagnostics::Failure &operation_failure) {
            const bool compact_header = o.size == 64;
            if (!compact_header) {
                for (std::size_t at = 0x20; at < 0x680; at += 64) {
                    if (!embedded(ctx, o, at, 32, 0x1e48cc0, image4, operation_failure)) {
                        return false;
                    }
                }
            }
            // MP 01cf63c0 的 64 字节天气头从 WeatherMap 引用开始。
            const std::size_t weather_map = compact_header ? 0 : 0x680;
            if (!ctx.asset_pointer(o, weather_map, 258, 0x1e48f30, operation_failure)) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    weather_map + 16,
                    Count::U32(weather_map + 8),
                    compact_header ? 240 : 224,
                    false,
                    0x1e48cc0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return body_1e402c0(c, row, current, operation_failure);
            })) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    weather_map + 32,
                    Count::U8(weather_map + 24),
                    8,
                    true,
                    0x1e48cc0,
                    operation_failure,
                    body_1e48cc0_light)) {
                return false;
            }

            return embedded(ctx,
                o,
                weather_map + 40,
                16,
                0x1e48cc0,
                [current](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return body_1e41570(c, row, current, operation_failure);
            },
                operation_failure);
        }
        bool body_1e2b020(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 8, Count::U32(0), 8, false, 0x1e2b020, operation_failure, {})) {
                return false;
            }

            return field_array(ctx, o, 16, Count::U32(4), 40, false, 0x1e2b020, operation_failure, read_variant_buffer);
        }
        bool body_1e429f0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!scoped_array(ctx, 3, o, 16, Count::U32(0), 1, false, 0x1e429f0, operation_failure, {})) {
                return false;
            }

            for (const auto [slot, count, stride] :
                {std::tuple{0x68, 4, 4}, std::tuple{0x70, 8, 4}, std::tuple{0x78, 12, 12}}) {
                if (!field_array(ctx, o, slot, Count::U32(count), stride, false, 0x1e429f0, operation_failure, {})) {
                    return false;
                }
            }
            if (!field_array(ctx, o, 0x80, Count::U32(0x88), 32, false, 0x1e429f0, operation_failure, body_1e2b020)) {
                return false;
            }

            return field_array(ctx, o, 0x90, Count::U32(0x98), 8, false, 0x1e429f0, operation_failure, {});
        }
        bool body_1e34920(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 8, Count::U32(0), 128, false, 0x1e34920, operation_failure, {})) {
                return false;
            }

            return field_array(ctx, o, 16, Count::U32(0), 4, false, 0x1e34920, operation_failure, {});
        }
        bool body_1e36460(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool image_field = o.size == 0x1fb68;
            // 原生 0x1cb42a0 新增 0x4f0 图像引用，后续槽与计数字段均后移 16 字节。
            const auto tail = [image_field](std::size_t at) {
                return image_field ? at + 16 : at;
            };
            for (const auto [slot, count, stride] : {
                     std::tuple{0x458, 0x450, 16},
                     std::tuple{0x468, 0x460, 0x928},
                     std::tuple{0x478, 0x470, 32},
                     std::tuple{0x488, 0x480, 0x1525c},
                     std::tuple{0x498, 0x490, 0xdc},
                 }) {
                if (!field_array(ctx, o, slot, Count::U32(count), stride, false, 0x1e36460, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 14, o, 0x4a0, Count::U32(0x490), 0xd0, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x4b0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!scoped_array(ctx, 14, o, 0x4c0, Count::U32(0x4b8), 0x290, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 0x4d0, Count::U32(0x4b8), 0xb4, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x4d8, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x4e0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (image_field && !ctx.asset_pointer(o, 0x4f0, 14, 0x1c38880, operation_failure)) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x4f0), Count::U32(tail(0x4e8)), 0xfc, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x500), Count::U32(tail(0x4f8)), 0x8c, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x510), Count::U32(tail(0x508)), 0x84, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, tail(0x528), Count::U8(tail(0x521)), 8, true, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, tail(0x530), Count::U8(tail(0x521)), 1, true, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x1f988), Count::U16(tail(0x1f982)), 8, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x1f990), Count::U32(tail(0x1f984)), 2, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            std::uint16_t active;
            if (!ctx.field<std::uint16_t>(o, tail(0x53c), active, operation_failure, 0x1e36460)) {
                return false;
            }
            std::uint16_t n = 0;
            if (active) {
                std::uint16_t count;
                if (!ctx.field<std::uint16_t>(o, tail(0x1f982), count, operation_failure, 0x1e36460)) {
                    return false;
                }
                n = count;
            }
            if (!field_array(ctx, o, tail(0x1f998), Count::Fixed(n), 2, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x1f9a0), Count::U32(tail(0x540)), 0xdc, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x1f9a8), Count::U32(tail(0x544)), 0x54, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            for (const auto [slot, count] : {
                     std::tuple{tail(0x1f9b0), tail(0x538)},
                     std::tuple{tail(0x1f9b8), tail(0x53a)},
                     std::tuple{tail(0x1f9c0), tail(0x53c)},
                     std::tuple{tail(0x1f9c8), tail(0x53e)},
                 }) {
                if (!field_array(ctx, o, slot, Count::U16(count), 0x50, false, 0x1e36460, operation_failure, {})) {
                    return false;
                }
            }
            if (!field_array(
                    ctx, o, tail(0x1f9d0), Count::U32(tail(0x540)), 4, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, tail(0x1f9d8), Count::U32(tail(0x548)), 4, false, 0x1e36460, operation_failure, {})) {
                return false;
            }

            if (ctx.wire_layout_choices.test(static_cast<std::size_t>(WireLayout::world_rootbeb0)) ||
                ctx.alternative(WireLayout::world_rootc538) || ctx.alternative(WireLayout::world_draw)) {
                if (!field_array(
                        ctx, o, tail(0x1f9e0), Count::U32(tail(0x54c)), 4, false, 0x1ea3630, operation_failure, {})) {
                    return false;
                }
            }
            if (!text(ctx, o, tail(0x1f9e8), 0x1e36460, operation_failure)) {
                return false;
            }

            if (!text(ctx, o, tail(0x1f9f0), 0x1e36460, operation_failure)) {
                return false;
            }

            for (std::size_t at = tail(0x1f9f8); at <= tail(0x1fb30); at += 24) {
                if (!embedded(ctx, o, at, 24, 0x1e36460, body_1e34920, operation_failure)) {
                    return false;
                }
            }
            return field_array(
                ctx, o, tail(0x1fb48), Count::U32(tail(0x540)), 96, false, 0x1e36460, operation_failure, {});
        }
        bool body_1e42350_image_row(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0x58, 14, 0x1dc1680, operation_failure);
        }
        bool body_1e42350(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!text(ctx, o, 8, 0x1e42350, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x68, 112, 0x1e42350, body_1e41b20, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0xd8, 384, 0x1e42350, body_1e45f20, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x258, 0x57b0, 0x1e42350, body_1e446d0, operation_failure)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 0x5a10, Count::U32(0x5a08), 280, false, 0x1e42350, operation_failure,
                    [](Context &source, View row, diagnostics::Failure &failure) {
                return read_map_light_record(source, row, false, failure);
            })) {
                return false;
            }

            if (!embedded(ctx, o, 0x5a50, 80, 0x1e42350, body_1e2e160, operation_failure)) {
                return false;
            }

            if (!field_array(
                    ctx, o, 0x5ab0, Count::Fixed(1), 0x230, false, 0x1e42350, operation_failure, body_1e43ab0)) {
                return false;
            }

            if (!embedded(ctx, o, 0x5ab8, 144, 0x1e42350, body_1e44160, operation_failure)) {
                return false;
            }

            if (!field_array(ctx, o, 0x5b50, Count::I32(0x5b48), 24, false, 0x1e42350, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    0x5b68,
                    Count::I32(0x5b5c),
                    96,
                    false,
                    0x1e42350,
                    operation_failure,
                    body_1e42350_image_row)) {
                return false;
            }

            if (!field_array(ctx, o, 0x6438, Count::U64(0x6430), 32, false, 0x1e42350, operation_failure, {})) {
                return false;
            }

            if (!embedded(ctx, o, 0x6440, 56, 0x1e42350, body_1e3af80, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x6478, 32, 0x1e42350, body_1e483f0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x6498, 32, 0x1e42350, body_1e431c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x64b8, 369, 0x1e49350, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x64c8, 10, 0x1dc1420, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x64d0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x64d8, 142, 0x1e489e0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x64e0, 72, 0x1e42350, body_1e37df0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x6528, 16, 0x1e42350, body_1e377f0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0x6538, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x6558, 40, 0x1e42350, body_1e43880, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x6580, 64, 0x1e42350, body_1e42de0, operation_failure)) {
                return false;
            }

            for (std::size_t at = 0x6ac8; at < 0xa9c8; at += 8) {
                if (!ctx.asset_pointer(o, at, 42, 0x1e46e10, operation_failure)) {
                    return false;
                }
            }
            if (!field_array(
                    ctx, o, 0xa9d0, Count::U32(0xa9cc), 16, false, 0x1e42350, operation_failure, body_1e3dde0)) {
                return false;
            }

            if (!embedded(ctx,
                    o,
                    0xaa10,
                    0x6c0,
                    0x1e42350,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return body_1e48cc0(c, row, false, operation_failure);
            },
                    operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0xb0d0, 270, 0x1e495b0, operation_failure)) {
                return false;
            }

            for (const auto at : {0xb0d8, 0xb178, 0xb218, 0xb2b8}) {
                if (!embedded(ctx, o, at, 160, 0x1e42350, body_1e429f0, operation_failure)) {
                    return false;
                }
            }
            return field_array(
                ctx, o, 0xb358, Count::Fixed(1), 0x1fb58, true, 0x1e42350, operation_failure, body_1e36460);
        }
        bool expanded_world(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            // 扩展 World 声明按原生加载顺序读取；不从不透明内联存储推断依赖。
            const bool compact = o.size == 0xc528;
            const bool material_slot = o.size == 0xc538;
            const bool world_beb0 = o.size == 0xbeb0;
            const std::uint32_t rva = world_beb0 ? 0x1cef740 : material_slot ? 0x1ddce60 : compact ? 0x1cc1100 : 0x1eafee0;
            // 原生 0x1cc1100 声明 0xc528 字节，0x5ca8 后的字段均前移八字节。
            const auto tail = [compact, material_slot](std::size_t at) {
                return compact ? at - 8 : material_slot && at >= 0x7698 ? at + 8 : at;
            };
            if (!text(ctx, o, 8, rva, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x68, 112, rva, body_1e41b20, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0xd8, 384, rva, body_1e45f20, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x258, 0x59b8, rva, body_1e446d0, operation_failure)) {
                return false;
            }

            // MP 01cef851–01cef8e9 用同一个灯记录读取器消费 0xbeb0 World 的原灯表。
            const auto light_record = [world_beb0](Context &source, View row, diagnostics::Failure &failure) {
                return read_map_light_record(source, row, world_beb0, failure);
            };
            if (!field_array(ctx, o, 0x5c18, Count::U32(0x5c10), 280, false, rva, operation_failure, light_record)) {
                return false;
            }

            if (!embedded(ctx, o, 0x5c58, 80, rva, body_1e2e160, operation_failure)) {
                return false;
            }

            const std::size_t environment = world_beb0 ? 0x5cb0 : tail(0x5cb8);
            if (!field_array(
                    ctx, o, environment, Count::Fixed(1), 0x238, false, rva, operation_failure, body_1e43ab0)) {
                return false;
            }

            if (!embedded(ctx, o, environment + 8, 144, rva, body_1e44160, operation_failure)) {
                return false;
            }

            if (!field_array(
                    ctx, o, environment + 0xa0, Count::I32(environment + 0x98), 24, false, rva, operation_failure)) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    tail(0x6d30),
                    Count::I32(tail(0x6d28)),
                    96,
                    false,
                    rva,
                    operation_failure,
                    body_1e42350_image_row)) {
                return false;
            }

            if (!field_array(ctx, o, tail(0x7600), Count::U64(tail(0x75f8)), 32, false, rva, operation_failure, {})) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x7608), 56, rva, body_1e3af80, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x7640), 32, rva, body_1e483f0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x7660), 32, rva, body_1e431c0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, tail(0x7680), 369, 0x1eb7220, operation_failure)) {
                return false;
            }

            // SP455 0x1ddce60：此处保留独立的材质槽，后接图像槽和水结构引用。
            if (material_slot && !ctx.asset_pointer(o, 0x7690, 10, 0x1d569e0, operation_failure)) {
                return false;
            }
            if (!ctx.asset_pointer(o, material_slot ? 0x7698 : tail(0x7690), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, tail(0x7698), 142, 0x1eb6870, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x76a0), 72, rva, body_1e37df0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx,
                    o,
                    tail(0x76e8),
                    16,
                    rva,
                    world_beb0    ? world_image_rows64
                        : compact ? compact_world_image_rows
                                  : body_1e377f0,
                    operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, tail(0x76f8), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x7718), 40, rva, body_1e43880, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, tail(0x7740), 64, rva, body_1e42de0, operation_failure)) {
                return false;
            }

            for (std::size_t at = tail(0x7c88); at < tail(0xbb88); at += 8) {
                if (!ctx.asset_pointer(o, at, 42, 0x1eb4bb0, operation_failure)) {
                    return false;
                }
            }
            if (!field_array(
                    ctx, o, tail(0xbb90), Count::U32(tail(0xbb8c)), 16, false, rva, operation_failure, body_1e3dde0)) {
                return false;
            }

            if (!embedded(ctx,
                    o,
                    tail(0xbbd0),
                    world_beb0 ? 64 : 0x6c0,
                    rva,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return body_1e48cc0(c, row, true, operation_failure);
            },
                    operation_failure)) {
                return false;
            }

            // MP 01cefc76–01cefd34 的天气头缩短，后面的变形和分区字段仍按原顺序读取。
            const std::size_t deformation = world_beb0 ? 0xbc10 : tail(0xc290);
            if (!ctx.asset_pointer(o, deformation, 270, 0x1eb7490, operation_failure)) {
                return false;
            }

            for (const auto relative_offset : {8u, 0xa8u, 0x148u, 0x1e8u}) {
                const auto at = deformation + relative_offset;
                if (!embedded(ctx, o, at, 160, rva, body_1e429f0, operation_failure)) {
                    return false;
                }
            }
            return field_array(ctx,
                o,
                deformation + 0x288,
                Count::Fixed(1),
                compact || world_beb0 ? 0x1fb68 : 0x1fb58,
                true,
                rva,
                operation_failure,
                body_1e36460);
        }
        bool body_1e3ead0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 0x28, Count::U32(0x1c), 2, false, 0x1e3ead0, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 0x30, Count::U32(0x1c), 8, false, 0x1e3ead0, operation_failure, {})) {
                return false;
            }

            return field_array(ctx, o, 0x38, Count::U32(0x20), 8, false, 0x1e3ead0, operation_failure, image);
        }
        /** @brief 168B 水输入新增表的16B图像行；只解释数量与原始引用。 */
        bool water_image_rows(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 8, Count::U32(0), 8, false, 0x1cbd0d0, operation_failure, image);
        }
        /** @brief 1CBD330的40B输入头，三个来源数组按原生顺序消费。 */
        bool water_input_rows(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 0x10, Count::U32(0xc), 8, false, 0x1cbd330, operation_failure, image)) {
                return false;
            }
            if (!field_array(ctx, o, 0x18, Count::U32(4), 16, false, 0x1cbd330, operation_failure, water_image_rows)) {
                return false;
            }
            return field_array(ctx, o, 0x20, Count::U32(8), 20, false, 0x1cbd330, operation_failure, {});
        }
        bool body_1e3ee00(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool expanded_grid = o.size == 168;
            const auto slot = [expanded_grid](std::size_t offset) {
                return expanded_grid ? offset + (offset < 0x58 ? 8 : 16) : offset;
            };
            if (!field_array(
                    ctx, o, slot(0x48), Count::U32(0x2c), 64, false, 0x1e3ee00, operation_failure, body_1e3ead0)) {
                return false;
            }

            if (!field_array(ctx, o, slot(0x50), Count::U32(0x30), 48, false, 0x1e3ee00, operation_failure, {})) {
                return false;
            }
            if (expanded_grid &&
                !field_array(
                    ctx, o, 0x60, Count::U32(0x48), 40, false, 0x1cbd920, operation_failure, water_input_rows)) {
                return false;
            }

            if (!field_array(ctx, o, slot(0x58), Count::U32(0x34), 8, false, 0x1e3ee00, operation_failure, image)) {
                return false;
            }

            if (!field_array(ctx, o, slot(0x60), Count::U32(0x38), 8, false, 0x1e3ee00, operation_failure, image)) {
                return false;
            }

            if (!scoped_array(ctx,
                    3,
                    o,
                    slot(0x68),
                    Count::U32(0x30),
                    expanded_grid ? 0xf0 : 0xd0,
                    false,
                    0x1e3ee00,
                    operation_failure,
                    {})) {
                return false;
            }
            ctx.describe_field(o, 0x30, "grid_tile_count");
            ctx.describe_field(o, slot(0x50), "grid_tile_records", "grid_tile_count");
            ctx.describe_field(o, slot(0x68), "grid_tile_shader_records", "grid_tile_count");

            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(o, slot(0x78), read_1, operation_failure, 0x1e3ee00)) {
                return false;
            }
            if (read_1 != 0) {
                std::int32_t n;
                if (!water_grid_count(ctx, o, n, operation_failure)) {
                    return false;
                }

                if (n < 0) {
                    operation_failure = ctx.failure(0x1e3ee00,
                        slot(0x78),
                        "invalid_input",
                        qcodex::localization::message("message.world-inputs.negative_water_grid_extent"));
                    return false;
                }
                if (!scoped_array(ctx, 3, o, slot(0x78), Count::Fixed(n), 4, false, 0x1e3ee00, operation_failure, {})) {
                    return false;
                }
                ctx.describe_field(o, 0x3c, "grid_width");
                ctx.describe_field(o, 0x40, "grid_height");
                ctx.describe_field(o, slot(0x78), "grid_record_indices", "grid_width * grid_height + 1");
            }

            return scoped_array(ctx, 3, o, slot(0x88), Count::U32(0x44), 16, false, 0x1e3ee00, operation_failure, {});
        }
        bool body_1ef7fc0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(o, 0x20, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!scoped_array(ctx, 3, o, 0x28, Count::U32(0x18), 16, false, 0x1ef7fc0, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 3, o, 0x30, Count::U32(0x1c), 2, false, 0x1ef7fc0, operation_failure, {});
        }
        bool body_1ef7c90(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const bool current = o.size == 248 || o.size == 264;
                const bool expanded_grid = o.size == 264;
                if (!current) {
                    if (!ctx.asset_pointer(o, 8, 10, 0x1dc1420, operation_failure)) {
                        return false;
                    }
                }
                if (!ctx.asset_pointer(o, current ? 8 : 16, 14, 0x1e29540, operation_failure)) {
                    return false;
                }

                if (!embedded(ctx,
                        o,
                        current ? 16 : 24,
                        expanded_grid ? 168 : 152,
                        0x1eac790,
                        body_1e3ee00,
                        operation_failure)) {
                    return false;
                }

                return field_array(ctx,
                    o,
                    expanded_grid ? 0xb8
                        : current ? 0xa8
                                  : 0xb0,
                    Count::Fixed(1),
                    64,
                    false,
                    0x1ef7c90,
                    operation_failure,
                    body_1ef7fc0);
            }, operation_failure);
        }
        bool body_1e4b7a0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t at = 8; at < 0x50; at += 8) {
                    if (!ctx.asset_pointer(o, at, 58, 0x1df1a50, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool body_1f0b3c0_state(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 257, 0x1e40ca0, operation_failure);
        }
        bool body_1f0b3c0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!ctx.asset_pointer(o, 24, 276, 0x1f0b7f0, operation_failure)) {
                    return false;
                }

                if (!field_array(
                        ctx, o, 32, Count::U32(12), 8, false, 0x1f0b3c0, operation_failure, body_1f0b3c0_state)) {
                    return false;
                }

                if (!field_array(ctx, o, 40, Count::U32(12), 4, false, 0x1f0b3c0, operation_failure, {})) {
                    return false;
                }
                std::uint64_t read_2;
                if (!ctx.field<std::uint64_t>(o, 48, read_2, operation_failure, 0x1f0b3c0)) {
                    return false;
                }
                if (read_2 != 0) {
                    std::uint32_t read_1;
                    if (!ctx.field<std::uint32_t>(o, 12, read_1, operation_failure, 0x1f0b3c0)) {
                        return false;
                    }
                    const auto n = static_cast<std::uint32_t>(read_1 * std::uint32_t{8});
                    if (!field_array(ctx, o, 48, Count::Fixed(n), 4, false, 0x1f0b3c0, operation_failure, {})) {
                        return false;
                    }
                }

                if (!ctx.asset_pointer(o, 56, 281, 0x1f09220, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 64, 311, 0x1f08da0, operation_failure)) {
                    return false;
                }

                for (const auto at : {72, 80, 88, 96}) {
                    if (!ctx.asset_pointer(o, at, 295, 0x1f098c0, operation_failure)) {
                        return false;
                    }
                }
                if (!ctx.asset_pointer(o, 104, 392, 0x1e3ff90, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, o, 200, Count::U8(196), 1, false, 0x1f0b3c0, operation_failure, {})) {
                    return false;
                }
                return field_array(ctx, o, 216, Count::U8(208), 16, false, 0x1f0b3c0, operation_failure, read_buffer);
            }, operation_failure);
        }
        bool body_1e5d040(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!ctx.asset_pointer(o, 0x90, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x98, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0xb0, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0xb8, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0xc0, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0xc8, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, o, 0xd0, Count::U8(0x61), 8, true, 0x1e5d040, operation_failure, {})) {
                    return false;
                }
                if (!field_array(ctx, o, 0xd8, Count::U8(0x62), 8, true, 0x1e5d040, operation_failure, {})) {
                    return false;
                }
                return text(ctx, o, 0xe0, 0x1e5d040, operation_failure);
            }, operation_failure);
        }
        bool body_1f085c0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                // 当前 MP 的 0x1dc4b70 和 0x2153e50 均将曲线描述移到 +0x48。
                const auto shift = o.size == 168 ? 0x10u : 0u;
                if (!embedded(ctx, o, 0x58 - shift, 16, 0x1f085c0, weapon::body_1df25e0, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x68 - shift, 319, 0x1f08790, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x78 - shift, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x80 - shift, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x88 - shift, 129, 0x1e41040, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, 0x98 - shift, 327, 0x1f08a60, operation_failure)) {
                    return false;
                }

                return ctx.asset_pointer(o, 0xa8 - shift, 392, 0x1e3ff90, operation_failure);
            }, operation_failure);
        }
        bool body_1f09d20_weather(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 256, 0x1e3f960, operation_failure);
        }
        bool body_1f09d20_vfx(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(o, 0, 74, 0x1e80fa0, operation_failure);
        }
        bool body_1f09d20(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!field_array(ctx, o, 24, Count::U16(2), 16, true, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            for (const auto [slot, stride] :
                {std::tuple{32, 40}, std::tuple{40, 1}, std::tuple{48, 4}, std::tuple{56, 24}}) {
                if (!field_array(ctx, o, slot, Count::U16(2), stride, false, 0x1f09d20, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 13, o, 64, Count::U32(8), 24, true, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            if (!scoped_array(ctx, 13, o, 72, Count::U32(12), 8, true, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, o, 80, Count::U16(2), 1, false, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            const std::size_t shift = o.size == 192 ? 8 : 0;
            if (shift) {
                if (!field_array(ctx, o, 96, Count::U16(2), 1, false, 0x1f83870, operation_failure, {})) {
                    return false;
                }

                if (!field_array(ctx, o, 104, Count::U32(20), 2, false, 0x1f83870, operation_failure, {})) {
                    return false;
                }

                if (!scoped_array(ctx, 11, o, 112, Count::U32(20), 4, false, 0x1f83870, operation_failure, {})) {
                    return false;
                }

                if (!scoped_array(ctx, 11, o, 120, Count::U16(2), 4, false, 0x1f83870, operation_failure, {})) {
                    return false;
                }

            } else {
                if (!scoped_array(ctx, 11, o, 96, Count::U32(4), 4, false, 0x1f09d20, operation_failure, {})) {
                    return false;
                }

                if (!scoped_array(ctx, 11, o, 104, Count::U16(2), 4, false, 0x1f09d20, operation_failure, {})) {
                    return false;
                }

                if (!scoped_array(ctx, 11, o, 112, Count::U16(2), 4, false, 0x1f09d20, operation_failure, {})) {
                    return false;
                }
            }
            if (!scoped_array(ctx, 13, o, 120 + shift, Count::U32(16), 1, true, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, 136 + shift, Count::U16(2), 8, true, 0x1f09d20, operation_failure, body_1f09d20_weather)) {
                return false;
            }

            if (!field_array(ctx,
                    o,
                    144 + shift,
                    Count::Fixed(1),
                    24,
                    false,
                    0x1f09d20,
                    operation_failure,
                    auxiliary::body_1e01ca0)) {
                return false;
            }

            if (!field_array(ctx, o, 152 + shift, Count::U16(2), 8, true, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, o, 160 + shift, Count::U16(2), 8, true, 0x1f09d20, operation_failure, body_1f09d20_vfx)) {
                return false;
            }

            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(o, 4, read_1, operation_failure, 0x1f09d20)) {
                return false;
            }
            const auto n = static_cast<std::uint32_t>(read_1 * std::uint32_t{3});
            if (!scoped_array(ctx, 11, o, 168 + shift, Count::Fixed(n), 4, false, 0x1f09d20, operation_failure, {})) {
                return false;
            }

            return scoped_array(ctx, 11, o, 176 + shift, Count::U16(2), 6, false, 0x1f09d20, operation_failure, {});
        }
        bool script_string(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (std::uint32_t validated_count;
                !ctx.field<std::uint32_t>(o, 0, validated_count, operation_failure, 0x24da830)) {
                return false;
            }
            if (std::uint32_t validated_count;
                !ctx.physical<std::uint32_t>(validated_count, operation_failure, 0x24da830, 0)) {
                return false;
            }

            return true;
        }
        bool body_1f097a0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return field_array(ctx, o, 16, Count::U8(8), 16, true, 0x1f097a0, operation_failure, {});
        }
        /** @brief 两种 440 字节布局优先使用名称池中已核验的曲线表定位。 */
        bool weather_state440_mp(Context &ctx, View root, bool &current, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1dc8af0;
            const auto curve_source = [&](std::size_t slot, bool &bound) {
                std::uint64_t key;
                std::uint8_t count;
                if (!ctx.field<std::uint64_t>(root, slot, key, operation_failure, rva) ||
                    !ctx.field<std::uint8_t>(root, slot + 8, count, operation_failure, rva)) {
                    return false;
                }
                const auto value = ctx.data.name_pool.find(key);
                bound = key && !(key >> 60) && count && value != ctx.data.name_pool.end() &&
                    value->second.size == std::size_t(count) * 24 && ctx.data.verified_names.contains(key);
                return true;
            };
            bool moved_curve, original_curve;
            if (!curve_source(0x40, moved_curve) || !curve_source(0x48, original_curve)) {
                return false;
            }
            current = moved_curve != original_curve ? moved_curve : ctx.alternative(WireLayout::weather_state440_mp);
            return true;
        }
        bool body_1f0c2e0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const std::size_t shift = o.size == 448 ? 16 : o.size == 440 ? 8 : 0;
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!field_array(ctx, o, 16, Count::U32(8), 8, true, 0x1f0c2e0, operation_failure, {})) {
                    return false;
                }
                if (!field_array(ctx, o, 32, Count::U32(24), 12, true, 0x1f0c2e0, operation_failure, script_string)) {
                    return false;
                }

                bool current_mp = false;
                if (o.size == 440 && !weather_state440_mp(ctx, o, current_mp, operation_failure)) {
                    return false;
                }
                if (current_mp) {
                    ctx.edit(ctx.data.compact_mp_weather_states, o) = true;
                }
                if (!embedded(
                        ctx, o, current_mp ? 0x40 : 0x48, 16, 0x1f0c2e0, weapon::body_1df25e0, operation_failure)) {
                    return false;
                }

                View expanded;
                const auto descriptor_offset = shift && !current_mp ? 0x68 : 0x60;
                const auto descriptor_size = o.size == 448 || current_mp ? 192 : 184;
                if (!ctx.subview(o, descriptor_offset, descriptor_size, expanded, operation_failure, 0x1f0c2e0)) {
                    return false;
                }
                ctx.observe_embedded(o, expanded, "weather_descriptor");
                if (!body_1f09d20(ctx, expanded, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx,
                        o,
                        288 + shift,
                        Count::U32(280 + shift),
                        24,
                        true,
                        0x1f0c2e0,
                        operation_failure,
                        body_1f097a0)) {
                    return false;
                }

                for (const auto at : {296, 304, 312, 320, 328, 336}) {
                    if (!ctx.asset_pointer(o, at + shift, 372, 0x1f0a970, operation_failure)) {
                        return false;
                    }
                }
                const auto tail_count = Count::U8(current_mp ? 0x2b : 0x2d);
                if (!field_array(ctx, o, 344 + shift, tail_count, 8, true, 0x1f0c2e0, operation_failure, {})) {
                    return false;
                }
                return field_array(ctx, o, 352 + shift, tail_count, 1, true, 0x1f0c2e0, operation_failure, {});
            }, operation_failure);
        }
        bool body_1e13e10(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ctx.check(operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(o, 0, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            return field_array(ctx, o, 8, Count::Fixed(1), 28, true, 0x1e13e10, operation_failure, {});
        }
        bool body_1ecf780(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (const auto slot : {0, 8, 16}) {
                if (!field_array(ctx, o, slot, Count::U32(0x30), 4, true, 0x1ecf780, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e14450(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!field_array(ctx, o, 0x10, Count::U32(12), 80, false, 0x1e14450, operation_failure, body_1e13e10)) {
                    return false;
                }

                for (const auto slot : {0x18, 0x20}) {
                    if (!field_array(
                            ctx, o, slot, Count::Fixed(1), 56, true, 0x1e14450, operation_failure, body_1ecf780)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool surface_fx_row(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            for (std::size_t at = 0; at < 0x208; at += 8) {
                if (!ctx.check(operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(o, at, 58, 0x1df1a50, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool body_1edf1e0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!field_array(
                        ctx, o, 8, Count::I32(0x18), 0x208, false, 0x1edf1e0, operation_failure, surface_fx_row)) {
                    return false;
                }

                return scoped_array(ctx, 11, o, 0x10, Count::I32(0x1c), 1, false, 0x1edf1e0, operation_failure, {});
            }, operation_failure);
        }
        struct WorldLayout {
            std::uint32_t kind;
            std::size_t size;
            bool (*body)(Context &, View, diagnostics::Failure &);
        };
        constexpr WorldLayout layouts[] = {{59, 32, body_1edf1e0},
            {127, 48, body_1e14450},
            {142, 232, body_1ef7c90},
            {146, 232, body_1e5d040},
            {256, 176, body_1f085c0},
            {257, 384, body_1f0c2e0},
            {258, 224, body_1f0b3c0},
            {270, 80, body_1e4b7a0}};
    } // namespace
    bool world_inputs_supports(std::uint32_t kind) {
        return kind == 41 || std::ranges::find(layouts, kind, &WorldLayout::kind) != std::end(layouts);
    }
    bool walk_world_inputs(Context &c, diagnostics::Failure &operation_failure) {
        if (c.kind == 41) {
            const auto world_beb0 = c.alternative(WireLayout::world_rootbeb0);
            const auto rootc538 = !world_beb0 && c.alternative(WireLayout::world_rootc538);
            const auto expanded = world_beb0 || rootc538 || c.alternative(WireLayout::world_draw);
            const auto compact = !world_beb0 && !rootc538 && expanded && c.alternative(WireLayout::world_compact_root);
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(16, read_1, operation_failure)) {
                return false;
            }
            const auto [v, recurse] = read_1;
            if (recurse) {
                if (!c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    if (!field_array(c,
                            v,
                            8,
                            Count::Fixed(1),
                            world_beb0     ? 0xbeb0
                                : rootc538 ? 0xc538
                                : expanded ? (compact ? 0xc528 : 0xc530)
                                           : 0xb370,
                            false,
                            0x1e421c0,
                            operation_failure,
                            expanded ? expanded_world : body_1e42350)) {
                        return false;
                    }
                    c.describe_field(v, 8, "world");
                    return true;
                }, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        const auto it = std::ranges::find(layouts, c.kind, &WorldLayout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.world-inputs.world_dependency_has_no_physical_reader"));
            return false;
        }
        const auto size = c.kind == 142 && c.alternative(WireLayout::water_root256) ? 256u
            : c.kind == 142 && c.alternative(WireLayout::water_root264)             ? 264u
            : c.kind == 142 && c.alternative(WireLayout::water_system)              ? 248u
            : c.kind == 256 && c.alternative(WireLayout::weather_root168)           ? 168u
            : c.kind == 256 && c.alternative(WireLayout::weather_root)              ? 184u
            : c.kind == 257 && c.alternative(WireLayout::weather_state440)          ? 440u
            : c.kind == 257 && c.alternative(WireLayout::weather_state)             ? 448u
                                                                                    : it->size;
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
        if (!c.read(size, read_2, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_2;
        if (recurse) {
            if (!it->body(c, v, operation_failure)) {
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
