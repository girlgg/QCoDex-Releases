#include <qcodex/localization/message.hpp>
// Remaining variant input roots from the frozen IW FF25 variants.rs chain.
#include "variant_buffers.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool ref_block(Context &c,
            View v,
            std::size_t at,
            std::size_t n,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, n, stride, gate, rva, child, true, validation, operation_failure);
        }
        bool unsigned_array(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, count_at, n, operation_failure, rva)) {
                return false;
            }
            return ref_block(c, v, at, n, stride, gate, rva, operation_failure, child);
        }
        bool signed_array(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            std::int32_t n;
            if (!c.field<std::int32_t>(v, count_at, n, operation_failure, rva)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(rva,
                    count_at,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_field_array_count"));
                return false;
            }
            return ref_block(c, v, at, static_cast<std::size_t>(n), stride, gate, rva, operation_failure, child);
        }
        bool raw_bytes(Context &c,
            View v,
            std::size_t at,
            std::size_t bytes,
            std::uint32_t rva,
            bool gate,
            diagnostics::Failure &operation_failure) {
            return ref_block(c, v, at, 1, bytes, gate, rva, operation_failure);
        }
        bool embedded(Context &c,
            View v,
            std::size_t at,
            std::size_t size,
            std::uint32_t rva,
            const Child &child,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, at, size, read_1, operation_failure, rva)) {
                return false;
            }
            return child(c, read_1, operation_failure);
        }
        bool asset_pointer(Context &c,
            View v,
            std::size_t at,
            std::uint32_t kind,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, at, kind, rva, operation_failure);
        }
        bool shared_1e07020(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(1, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1e07020)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 12, read_2, operation_failure, 0x1e07020)) {
                    return false;
                }
                const auto bytes = read_1, flags = read_2;
                return raw_bytes(c, v, 0, (flags & 0x80000000u) ? bytes : 0, 0x1e07020, true, operation_failure);
            }, operation_failure);
        }
        bool pointer136(Context &, View, diagnostics::Failure &operation_failure);
        bool row_1e2c760(Context &c, View v, diagnostics::Failure &operation_failure) {
            return unsigned_array(c, v, 0, 8, 1, false, 0x1e2c760, operation_failure);
        }
        bool buffer_pair(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!embedded(c, v, 0, 40, 0x1e478d0, read_variant_buffer, operation_failure)) {
                return false;
            }

            return embedded(c, v, 40, 40, 0x1e478d0, read_variant_buffer, operation_failure);
        }
        bool body_1e223f0(Context &, View, bool, diagnostics::Failure &operation_failure);
        bool body_1e37c60(Context &, View, diagnostics::Failure &operation_failure);
        bool body_1e43560(Context &, View, diagnostics::Failure &operation_failure);
        bool body_1e47f60(Context &, View, diagnostics::Failure &operation_failure);
        bool body_1e058b0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e05ce0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e21d30(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e22020(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2bfc0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2cb80(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2cd80(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2cf40(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2d4e0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2d690(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2eb80(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2ed40(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e2ee60(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e305d0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e32990(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e37a60(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e38e10(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3bc50(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e3daa0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e46980(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e46bf0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e478d0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e47dd0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e48140(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ed71a0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1ed73a0(Context &ctx, View o, diagnostics::Failure &operation_failure);
        bool body_1e058b0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!string_field(ctx, o, 0x20, 0x1e058b0, operation_failure)) {
                    return false;
                }

                if (!ref_block(ctx, o, 8, 1, 0x28, false, 0x1e058b0, operation_failure, body_1e05ce0)) {
                    return false;
                }

                if (!unsigned_array(ctx, o, 0x28, 0x4c, 1, false, 0x1e058b0, operation_failure, {})) {
                    return false;
                }
                if (!unsigned_array(ctx, o, 0x30, 0x50, 1, false, 0x1e058b0, operation_failure, {})) {
                    return false;
                }
                if (!unsigned_array(ctx, o, 0x60, 0x58, 0x18, false, 0x1e058b0, operation_failure, {})) {
                    return false;
                }
                return unsigned_array(ctx, o, 0x70, 0x68, 4, false, 0x1e058b0, operation_failure, {});
            }, operation_failure);
        }
        bool body_1e05ce0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 8, 0, 0x18, false, 0x1e05ce0, operation_failure, body_1ed71a0);
        }
        bool body_1e21d30(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!unsigned_array(ctx, o, 0, 8, 0x28, false, 0x1e21d30, operation_failure, body_1e22020)) {
                return false;
            }

            return asset_pointer(ctx, o, 0x10, 10, 0x1e21d30, operation_failure);
        }
        bool body_1e22020(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!unsigned_array(ctx, o, 0, 0x18, 32, false, 0x1e22020, operation_failure, {})) {
                return false;
            }

            if (!unsigned_array(ctx, o, 8, 0x1c, 2, false, 0x1e22020, operation_failure, {})) {
                return false;
            }

            return unsigned_array(ctx, o, 0x10, 0x20, 0x14, false, 0x1e22020, operation_failure, {});
        }
        bool body_1e2bfc0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint16_t a;
            if (!ctx.field<std::uint16_t>(o, 0x24, a, operation_failure, 0x1e2bfc0)) {
                return false;
            }
            std::uint16_t b;
            if (!ctx.field<std::uint16_t>(o, 0x26, b, operation_failure, 0x1e2bfc0)) {
                return false;
            }
            std::uint16_t d;
            if (!ctx.field<std::uint16_t>(o, 6, d, operation_failure, 0x1e2bfc0)) {
                return false;
            }
            if (!ref_block(ctx, o, 0x28, a, 4, false, 0x1e2bfc0, operation_failure, {})) {
                return false;
            }

            if (!ref_block(ctx, o, 0x30, b, 4, false, 0x1e2bfc0, operation_failure, {})) {
                return false;
            }

            {
                if (!ctx.with_stream(14, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    return unsigned_array(ctx, o, 0x38, 0, 64, true, 0x1e2bfc0, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }
            };
            if (!unsigned_array(ctx, o, 0x40, 0, 4, false, 0x1e2bfc0, operation_failure, {})) {
                return false;
            }

            if (!ref_block(ctx, o, 0x50, d, 0x18, false, 0x1e2bfc0, operation_failure, {})) {
                return false;
            }

            return unsigned_array(ctx, o, 0x58, 0, 16, false, 0x1e2bfc0, operation_failure, {});
        }
        bool body_1e2cb80(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint64_t owner;
            std::uint32_t count;
            if (!ctx.field(o, 8, owner, operation_failure, 0x1dc640b) ||
                !ctx.field(o, 4, count, operation_failure, 0x1dc6459)) {
                return false;
            }
            // SP392B根下的1DC6390按96N读取，子记录1DC65B0再按80N读取。
            const auto row_bytes =
                ctx.wire_layout_choices.test(static_cast<std::size_t>(WireLayout::world_transient)) ||
                    (owner && count && ctx.alternative(WireLayout::world_transient_cell_rows96))
                ? 96
                : 88;
            return unsigned_array(ctx, o, 8, 4, row_bytes, false, 0x1e2cb80, operation_failure, body_1e2cd80);
        }
        bool body_1e2cd80(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const auto row_bytes = o.size == 96 ? 80 : 72;
            if (!unsigned_array(ctx, o, 8, 4, row_bytes, false, 0x1e2cd80, operation_failure, body_1e2cf40)) {
                return false;
            }

            return embedded(ctx, o, 0x10, row_bytes, 0x1e2cd80, body_1e2cf40, operation_failure);
        }
        bool body_1e2cf40(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool expanded = o.size == 80;
            if (!unsigned_array(
                    ctx, o, expanded ? 0x10 : 8, expanded ? 8 : 4, 0x24, false, 0x1e2cf40, operation_failure, {})) {
                return false;
            }

            if (!unsigned_array(ctx,
                    o,
                    expanded ? 0x20 : 0x18,
                    expanded ? 0x18 : 0x10,
                    2,
                    false,
                    0x1e2cf40,
                    operation_failure,
                    {})) {
                return false;
            }

            return embedded(ctx, o, expanded ? 0x28 : 0x20, 0x28, 0x1e2cf40, read_variant_buffer, operation_failure);
        }
        bool body_1e2d4e0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const auto row_bytes = o.size == 112 ? 96 : 88;
            if (!unsigned_array(ctx, o, 8, 0, row_bytes, false, 0x1e2d4e0, operation_failure, body_1e2d690)) {
                return false;
            }

            return embedded(ctx, o, 0x10, row_bytes, 0x1e2d4e0, body_1e2d690, operation_failure);
        }
        bool body_1e2d690(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            const bool expanded = o.size == 96;
            if (!unsigned_array(
                    ctx, o, expanded ? 0x10 : 8, expanded ? 8 : 4, 0x24, false, 0x1e2d690, operation_failure, {})) {
                return false;
            }

            if (!unsigned_array(ctx,
                    o,
                    expanded ? 0x20 : 0x18,
                    expanded ? 0x18 : 0x10,
                    2,
                    false,
                    0x1e2d690,
                    operation_failure,
                    {})) {
                return false;
            }

            return embedded(ctx, o, expanded ? 0x38 : 0x30, 0x28, 0x1e2d690, read_variant_buffer, operation_failure);
        }
        bool body_1e2eb80(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_block(ctx, o, 0, 1, 0x90, false, 0x1e2eb80, operation_failure, body_1e2ed40)) {
                return false;
            }

            if (!unsigned_array(ctx, o, 0x10, 8, 64, false, 0x1e2eb80, operation_failure, {})) {
                return false;
            }

            return ref_block(ctx, o, 0x18, 1, 0x80, false, 0x1e2eb80, operation_failure, body_1e2ee60);
        }
        bool body_1e2ed40(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 0x88, 0x80, 8, false, 0x1e2ed40, operation_failure, pointer136);
        }
        bool body_1e2ee60(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!embedded(ctx, o, 0x18, 0x28, 0x1e2ee60, body_1e305d0, operation_failure)) {
                return false;
            }

            if (!embedded(ctx, o, 0x40, 0x28, 0x1e2ee60, body_1e305d0, operation_failure)) {
                return false;
            }

            {
                if (!ctx.with_stream(6, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    return unsigned_array(ctx, o, 0x68, 8, 8, false, 0x1e2ee60, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }
            };
            return ctx.with_stream(6, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return unsigned_array(ctx, o, 0x70, 8, 32, false, 0x1e2ee60, operation_failure, {});
            }, operation_failure);
        }
        bool body_1e305d0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(6, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return unsigned_array(ctx, o, 0x20, 8, 1, false, 0x1e305d0, operation_failure, {});
            }, operation_failure);
        }
        bool body_1e32990(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint64_t index_owner, cell_owner;
            std::int32_t element_count;
            if (!ctx.field(o, 0x30, index_owner, operation_failure, 0x1dcc6b0) ||
                !ctx.field(o, 0x38, element_count, operation_failure, 0x1dcc6b0) ||
                !ctx.field(o, 0x80, cell_owner, operation_failure, 0x1dcc6b0)) {
                return false;
            }
            // SP455 1DCC6B0：即使根为392B，+0x30 仍读8N，+0x80 仍读112B。
            // 仅在实际非空字段可区分两种配方时启用独立选择。
            const bool expanded = ctx.wire_layout_choices.test(static_cast<std::size_t>(WireLayout::world_transient)) ||
                (((index_owner && element_count) || cell_owner) &&
                    ctx.alternative(WireLayout::world_transient_table112));
            if (!embedded(ctx, o, 0, 0x28, 0x1e32990, read_variant_buffer, operation_failure)) {
                return false;
            }

            if (!signed_array(ctx, o, 0x28, 0x38, 0x28, false, 0x1e32990, operation_failure, read_variant_buffer)) {
                return false;
            }

            if (!signed_array(ctx, o, 0x30, 0x38, expanded ? 8 : 4, false, 0x1e32990, operation_failure, {})) {
                return false;
            }

            return ref_block(
                ctx, o, 0x80, 1, expanded ? 0x70 : 0x68, false, 0x1e32990, operation_failure, body_1e2d4e0);
        }
        bool body_1e37a60(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 8, 4, 0x48, false, 0x1e37a60, operation_failure, body_1e37c60);
        }
        bool body_1e38e10(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            std::uint16_t n;
            if (!ctx.field<std::uint16_t>(o, 0, n, operation_failure, 0x1e38e10)) {
                return false;
            }
            if (!ref_block(ctx, o, 0x10, n, 2, false, 0x1e38e10, operation_failure, {})) {
                return false;
            }

            if (!ref_block(ctx, o, 0x18, n, 0x60c, false, 0x1e38e10, operation_failure, {})) {
                return false;
            }

            return unsigned_array(ctx, o, 0x20, 8, 32, false, 0x1e38e10, operation_failure, shared_1e07020);
        }
        bool body_1e3bc50(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 8, 0, 4, false, 0x1e3bc50, operation_failure, {});
        }
        bool body_1e3daa0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 8, 0, 0xa0, false, 0x1e3daa0, operation_failure, {});
        }
        bool body_1e46980(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!unsigned_array(ctx, o, 0, 0x10, 0x18, false, 0x1e46980, operation_failure, {})) {
                return false;
            }

            return unsigned_array(ctx, o, 8, 0x10, 16, false, 0x1e46980, operation_failure, row_1e2c760);
        }
        bool body_1e46bf0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!ref_block(ctx, o, 0x50, 2, 0x10, false, 0x1e46bf0, operation_failure, body_1e2cb80)) {
                return false;
            }

            std::uint64_t cell_owner;
            if (!ctx.field(o, 0x58, cell_owner, operation_failure, 0x1de1a17)) {
                return false;
            }
            // SP392B根的1DE1910亦请求224B，即两个112B子头；
            // 子头尺寸不能由根是否扩展为400B推断。
            const auto cell_bytes =
                ctx.wire_layout_choices.test(static_cast<std::size_t>(WireLayout::world_transient)) ||
                    (cell_owner && ctx.alternative(WireLayout::world_transient_cells112))
                ? 112
                : 104;
            return ref_block(ctx, o, 0x58, 2, cell_bytes, false, 0x1e46bf0, operation_failure, body_1e2d4e0);
        }
        bool body_1e478d0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return signed_array(ctx, o, 0, 8, 0x68, false, 0x1e478d0, operation_failure, buffer_pair);
        }
        bool body_1e47dd0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!embedded(ctx, o, 0, 0x28, 0x1e47dd0, read_variant_buffer, operation_failure)) {
                return false;
            }

            return signed_array(ctx, o, 0x28, 0x40, 4, false, 0x1e47dd0, operation_failure, {});
        }
        bool body_1e48140(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!unsigned_array(ctx, o, 0, 0x20, 8, false, 0x1e48140, operation_failure, {})) {
                return false;
            }

            if (!unsigned_array(ctx, o, 8, 0x24, 8, false, 0x1e48140, operation_failure, {})) {
                return false;
            }

            if (!unsigned_array(ctx, o, 0x10, 0x28, 0x18, false, 0x1e48140, operation_failure, {})) {
                return false;
            }

            return unsigned_array(ctx, o, 0x18, 0x28, 1, false, 0x1e48140, operation_failure, {});
        }
        bool body_1ed71a0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            return unsigned_array(ctx, o, 8, 0, 0x38, false, 0x1ed71a0, operation_failure, body_1ed73a0);
        }
        bool body_1ed73a0(Context &ctx, View o, diagnostics::Failure &operation_failure) {
            if (!asset_pointer(ctx, o, 8, 2, 0x1ed73a0, operation_failure)) {
                return false;
            }

            if (!asset_pointer(ctx, o, 0x10, 115, 0x1ed73a0, operation_failure)) {
                return false;
            }

            return unsigned_array(ctx, o, 0x30, 0x2c, 16, false, 0x1ed73a0, operation_failure, {});
        }
        bool pointer136(Context &c, View v, diagnostics::Failure &operation_failure) {
            return ref_block(c, v, 0, 1, 136, false, 0x1e32bb0, operation_failure, body_1e32990);
        }
        bool body_1e223f0(Context &c, View v, bool expanded, diagnostics::Failure &operation_failure) {
            for (const auto [at, count_at, stride] : {std::tuple{16, 104, 32},
                     std::tuple{24, 104, 32},
                     std::tuple{32, 104, expanded ? 128 : 48},
                     std::tuple{40, 120, 4}}) {
                if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return unsigned_array(c, v, at, count_at, stride, false, 0x1e223f0, operation_failure);
                }, operation_failure)) {
                    return false;
                }
            }
            if (!unsigned_array(c, v, 48, 132, 192, false, 0x1e223f0, operation_failure, body_1e21d30)) {
                return false;
            }

            if (!unsigned_array(c, v, 56, 104, 2, false, 0x1e223f0, operation_failure)) {
                return false;
            }

            if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return unsigned_array(c, v, 64, 108, 4, false, 0x1e223f0, operation_failure);
            }, operation_failure)) {
                return false;
            }

            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, 104, n, operation_failure, 0x1e223f0)) {
                return false;
            }
            if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return raw_bytes(c,
                    v,
                    80,
                    static_cast<std::uint32_t>(n + std::uint32_t{15}) & 0xfffffff0u,
                    0x1e223f0,
                    false,
                    operation_failure);
            }, operation_failure)) {
                return false;
            }

            if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return raw_bytes(c,
                    v,
                    88,
                    static_cast<std::size_t>(static_cast<std::uint32_t>(n + std::uint32_t{3}) & 0xfffffffcu) * 4,
                    0x1e223f0,
                    false,
                    operation_failure);
            }, operation_failure)) {
                return false;
            }

            if (!unsigned_array(c, v, 96, 128, 4, false, 0x1e223f0, operation_failure)) {
                return false;
            }

            if (!unsigned_array(c, v, 0, 136, 60, false, 0x1e223f0, operation_failure)) {
                return false;
            }

            return unsigned_array(c, v, 8, 136, 8, false, 0x1e223f0, operation_failure);
        }
        bool fx_definition(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 40, 2, 0x1e8cf40, operation_failure)) {
                return false;
            }

            for (const auto at : {24, 32, 48, 56}) {
                if (!c.asset_pointer(v, at, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {64, 72, 80, 88}) {
                if (!c.asset_pointer(v, at, 58, 0x1e5afe0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool fx_definitions(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!unsigned_array(c, v, 0, 28, 160, false, 0x1e8d2d0, operation_failure, fx_definition)) {
                return false;
            }

            if (!unsigned_array(c, v, 8, 32, 4, false, 0x1e8d2d0, operation_failure)) {
                return false;
            }

            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1e8d2d0)) {
                return false;
            }
            return ref_block(c, v, 16, read_1, 2, false, 0x1e8d2d0, operation_failure);
        }
        bool root40(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!embedded(c, v, 0x3f08, 64, 0x1e8d2d0, fx_definitions, operation_failure)) {
                    return false;
                }

                if (!embedded(c,
                        v,
                        0x3f48,
                        152,
                        0x1e8df70,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return body_1e223f0(c, v, true, operation_failure);
                },
                        operation_failure)) {
                    return false;
                }

                for (std::size_t at = 8; at < 0x3f08; at += 8) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(v, at, 128, 0x1e8f990, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        bool root128(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return ref_block(c, v, 8, 1, 8, false, 0x1e23f60, operation_failure);
                }, operation_failure)) {
                    return false;
                }

                const bool expanded = v.size == 184;
                return embedded(c,
                    v,
                    expanded ? 32 : 24,
                    152,
                    0x1e23f60,
                    [expanded](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!body_1e223f0(c, v, expanded, operation_failure)) {
                        return false;
                    }

                    return true;
                },
                    operation_failure);
            }, operation_failure);
        }
        bool body_1e37c60(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t n[6]{};
            for (std::size_t i = 0; i < 6; ++i) {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 4 + i * 4, read_1, operation_failure, 0x1e37c60)) {
                    return false;
                }
                n[i] = read_1;
            }
            const auto a = static_cast<std::uint32_t>(n[1] * n[0] * n[2]),
                       b = static_cast<std::uint32_t>(n[3] * n[4] * n[5] * std::uint32_t{3});
            if (!raw_bytes(c, v, 32, static_cast<std::size_t>(a) * 4, 0x1e37c60, false, operation_failure)) {
                return false;
            }

            if (!raw_bytes(c, v, 40, static_cast<std::size_t>(b) * 4, 0x1e37c60, false, operation_failure)) {
                return false;
            }

            return asset_pointer(c, v, 48, 14, 0x1e37c60, operation_failure);
        }
        bool body_1e43560(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 0, read_1, operation_failure, 0x1e43560)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 4, read_2, operation_failure, 0x1e43560)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            if (!c.with_stream(7, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return raw_bytes(c,
                    v,
                    24,
                    static_cast<std::uint32_t>(a + std::uint32_t{3}) & 0xfffffffcu,
                    0x1e43560,
                    false,
                    operation_failure);
            }, operation_failure)) {
                return false;
            }

            if (!c.with_stream(7, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return raw_bytes(c,
                    v,
                    32,
                    static_cast<std::size_t>(static_cast<std::uint32_t>(b + std::uint32_t{1}) & 0xfffffffeu) * 2,
                    0x1e43560,
                    false,
                    operation_failure);
            }, operation_failure)) {
                return false;
            }

            if (!c.with_stream(7, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return unsigned_array(c, v, 40, 8, 32, false, 0x1e43560, operation_failure);
            }, operation_failure)) {
                return false;
            }

            return c.with_stream(7, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return unsigned_array(c, v, 48, 16, 1, false, 0x1e43560, operation_failure);
            }, operation_failure);
        }
        bool body_1e47f60(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 56, read_1, operation_failure, 0x1e47f60)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 60, read_2, operation_failure, 0x1e47f60)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            if (!unsigned_array(c, v, 24, 48, 52, false, 0x1e47f60, operation_failure)) {
                return false;
            }

            if (!unsigned_array(c, v, 32, 52, 8, false, 0x1e47f60, operation_failure)) {
                return false;
            }

            return raw_bytes(c,
                v,
                40,
                static_cast<std::size_t>(static_cast<std::uint32_t>(a + b)) * 24,
                0x1e47f60,
                false,
                operation_failure);
        }
        bool descriptors96(Context &c, View v, diagnostics::Failure &operation_failure) {
            const std::size_t first = v.size == 3872 ? 32 : 24;
            for (std::size_t i = first; i < v.size; i += 120) {
                for (std::size_t j = 0; j < 3; ++j) {
                    if (!embedded(c, v, i + j * 40, 40, 0x1e47070, body_1e305d0, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        bool asset187(Context &c, View v, diagnostics::Failure &operation_failure) {
            return asset_pointer(c, v, 0, 187, 0x1e3d2e0, operation_failure);
        }
        bool root42(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                const std::size_t shift = v.size == 400 ? 8 : 0;
                const auto at = [&](std::size_t offset) {
                    return offset + shift;
                };
                if (!c.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return ref_block(c, v, 8, 1, 16, false, 0x1e47070, operation_failure);
                }, operation_failure)) {
                    return false;
                }

                if (!embedded(c, v, at(24), 56, 0x1e47070, body_1e43560, operation_failure)) {
                    return false;
                }

                if (!ref_block(c, v, at(80), 1, 16, false, 0x1e47070, operation_failure, body_1e3bc50)) {
                    return false;
                }

                std::uint64_t descriptor_token;
                if (!c.field<std::uint64_t>(v, at(88), descriptor_token, operation_failure, 0x1de1f67)) {
                    return false;
                }
                // SP392B根1DE1DB0的58子块也请求F20h，首记录位于20h；
                // 不能从根是否扩展推断该子块仍为旧F18h/首18h布局。
                const auto descriptor_bytes =
                    shift || (descriptor_token && c.alternative(WireLayout::world_transient_descriptors3872)) ? 3872
                                                                                                              : 3864;
                if (!ref_block(c, v, at(88), 1, descriptor_bytes, false, 0x1e47070, operation_failure, descriptors96)) {
                    return false;
                }

                if (!ref_block(c,
                        v,
                        at(96),
                        2,
                        8,
                        false,
                        0x1e47070,
                        operation_failure,
                        [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_1;
                    if (!c.field<std::uint64_t>(row, 0, read_1, operation_failure, 0x1e47ba0)) {
                        return false;
                    }
                    if (!read_1) {
                        return true;
                    }

                    std::int32_t n;
                    if (!c.field<std::int32_t>(v, at(104), n, operation_failure, 0x1e47ba0)) {
                        return false;
                    }
                    if (n < 0) {
                        operation_failure = c.failure(0x1e47ba0,
                            at(104),
                            "invalid_input",
                            qcodex::localization::message("message.variant-inputs.negative_signed_shape_count"));
                        return false;
                    }
                    // SP的392B根1DE1DB0亦通过1DE2940读取80N，
                    // 根尺寸与该子数组步长不是同一个布局选择。
                    const auto shape_bytes =
                        shift || (n && c.alternative(WireLayout::world_transient_shape80)) ? 80 : 72;
                    return ref_block(c,
                        row,
                        0,
                        static_cast<std::size_t>(n),
                        shape_bytes,
                        false,
                        0x1e47ba0,
                        operation_failure,
                        body_1e47dd0);
                })) {
                    return false;
                }
                if (!ref_block(c, v, at(112), 2, 16, false, 0x1e47070, operation_failure, body_1e478d0)) {
                    return false;
                }

                if (!ref_block(c, v, at(120), 1, 104, false, 0x1e47070, operation_failure, body_1e46bf0)) {
                    return false;
                }

                if (!embedded(c, v, at(128), 32, 0x1e47070, body_1e2eb80, operation_failure)) {
                    return false;
                }

                if (!ref_block(c, v, at(160), 1, 40, false, 0x1e47070, operation_failure, body_1e38e10)) {
                    return false;
                }

                if (!ref_block(c, v, at(168), 1, 96, false, 0x1e47070, operation_failure, body_1e2bfc0)) {
                    return false;
                }

                if (!ref_block(c, v, at(176), 1, 16, false, 0x1e47070, operation_failure, body_1e3daa0)) {
                    return false;
                }

                if (!ref_block(c, v, at(184), 1, 16, false, 0x1e47070, operation_failure, body_1e37a60)) {
                    return false;
                }

                if (!unsigned_array(c, v, at(232), at(192), 8, false, 0x1e47070, operation_failure, asset187)) {
                    return false;
                }

                if (!asset_pointer(c, v, at(240), 14, 0x1e47070, operation_failure)) {
                    return false;
                }

                if (!embedded(c, v, at(248), 80, 0x1e47070, body_1e47f60, operation_failure)) {
                    return false;
                }

                if (!embedded(c, v, at(328), 48, 0x1e47070, body_1e48140, operation_failure)) {
                    return false;
                }

                if (!asset_pointer(c, v, at(376), 381, 0x1e47070, operation_failure)) {
                    return false;
                }

                return ref_block(c, v, at(384), 1, 24, false, 0x1e47070, operation_failure, body_1e46980);
            }, operation_failure);
        }
    } // namespace
    bool variant_inputs_supports(std::uint32_t kind) {
        return kind == 40 || kind == 42 || kind == 120 || kind == 128;
    }
    bool walk_variant_inputs(Context &c, diagnostics::Failure &operation_failure) {
        if (c.kind == 40) {
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(0x40f8, read_1, operation_failure, 0x1e8f820, 0)) {
                return false;
            }
            const auto [v, recurse] = read_1;
            if (recurse) {
                if (!root40(c, v, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
        if (!c.read(c.kind == 42    ? (c.alternative(WireLayout::world_transient) ? 400 : 392)
                    : c.kind == 120 ? 128
                                    : (c.alternative(WireLayout::fx_transient) ? 184 : 176),
                read_2,
                operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_2;
        if (!recurse) {
            return true;
        }
        if (c.kind == 42) {
            return root42(c, v, operation_failure);
        }
        if (c.kind == 120) {
            return body_1e058b0(c, v, operation_failure);
        }
        return root128(c, v, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
