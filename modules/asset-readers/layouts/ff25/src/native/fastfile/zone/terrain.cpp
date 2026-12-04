// Frozen names/terrain.rs: physical kind117 terrain serialization only.
#include "field_arrays.hpp"
#include "variant_buffers.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using field_arrays::Count;
        using field_arrays::field_array;
        bool raw(Context &c,
            View v,
            std::size_t slot,
            std::size_t bytes,
            bool gate,
            diagnostics::Failure &operation_failure,
            std::uint32_t rva) {
            return field_array(c, v, slot, Count::Fixed(1), bytes, gate, rva, operation_failure);
        }
        bool buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, 16, read_1, operation_failure, 0x1e07020)) {
                return false;
            }
            return read_buffer(c, read_1, operation_failure);
        }
        bool gpu_buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, 40, read_1, operation_failure, 0x1e2d0c0)) {
                return false;
            }
            return read_variant_buffer(c, read_1, operation_failure);
        }
        bool part_buffers(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (std::size_t slot = 0; slot < v.size; slot += 8) {
                if (!field_array(c, v, slot, Count::Fixed(1), 40, true, 0x1ed4920, operation_failure, gpu_buffer)) {
                    return false;
                }
            }
            return true;
        }
        bool material(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool image(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool volumetric(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool layer_buffer(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool layer(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool mesh(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool index_row(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool descriptors(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool part(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool descriptor_tail(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool tile(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool sample_row(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool material(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(object, 0, 10, 0x1dc1420, operation_failure);
        }
        bool image(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(object, 0, 14, 0x1dc1680, operation_failure);
        }
        bool volumetric(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(object, 0, 126, 0x1e14d40, operation_failure);
        }
        bool layer_buffer(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!gpu_buffer(ctx, object, operation_failure)) {
                return false;
            }

            return field_array(ctx, object, 0x30, Count::U32(0x2c), 2, true, 0x1ed3200, operation_failure, {});
        }
        /** @brief 按地表行的已核验布局读取嵌入缓冲和声明资源。 */
        bool layer(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const bool extended_surface = object.size == 128;
            const std::size_t layer_stride = extended_surface ? 164 : 116;
            if (!ctx.with_stream(13, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return field_array(
                    ctx, object, 0x20, Count::U32(0x1c), layer_stride, true, 0x1ed30b0, operation_failure);
            }, operation_failure)) {
                return false;
            }

            View buffer;
            if (!ctx.subview(object, 0x30, 56, buffer, operation_failure, 0x1ed3200) ||
                !layer_buffer(ctx, buffer, operation_failure)) {
                return false;
            }
            if (!extended_surface) {
                return true;
            }

            // MP 01d8a965–01d8a9ed：+0x70 的 48 字节行按 +0x68 计数，行首是 kind 58 引用。
            return field_array(ctx,
                object,
                0x70,
                Count::U32(0x68),
                48,
                false,
                0x1d8a965,
                operation_failure,
                [](Context &ctx, View row, diagnostics::Failure &operation_failure) -> bool {
                return ctx.asset_pointer(row, 0, 58, 0x1c97b50, operation_failure);
            });
        }
        bool mesh(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!material(ctx, object, operation_failure)) {
                return false;
            }

            return raw(ctx, object, 8, 20, true, operation_failure, 0x1ed5700);
        }
        bool index_row(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return field_array(ctx, object, 0, Count::U32(8), 2, false, 0x1ed4fd0, operation_failure, {});
        }
        bool chunks(Context &ctx, View object, bool root1016, diagnostics::Failure &operation_failure) {
            const auto rva = 0x1ed3c90;
            if (!field_array(ctx, object, 0, Count::U32(0x10), 40, false, rva, operation_failure, gpu_buffer)) {
                return false;
            }

            if (!field_array(ctx, object, 8, Count::U32(0x14), 40, false, rva, operation_failure, gpu_buffer)) {
                return false;
            }

            if (!field_array(ctx, object, 0x18, Count::U32(0x28), 32, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, object, 0x20, Count::U32(0x2c), 8, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, object, 0x30, Count::U32(0x40), 4, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(ctx, object, 0x38, Count::U32(0x44), 4, false, rva, operation_failure, {})) {
                return false;
            }

            if (!ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return field_array(ctx, object, 0x60, Count::U32(0x54), 2, false, rva, operation_failure, {});
            }, operation_failure)) {
                return false;
            }

            const std::size_t shift = object.size == 472 ? 56 : 0;
            if (shift) {
                if (!field_array(ctx, object, 0x88, Count::U32(0x80), 2, false, 0x1f49ea0, operation_failure, {})) {
                    return false;
                }

                if (!field_array(ctx, object, 0x98, Count::U32(0x90), 1, false, 0x1f49ea0, operation_failure, {})) {
                    return false;
                }
            }
            if (!field_array(ctx,
                    object,
                    0xe8 + shift,
                    Count::U32(shift ? 0x110 : 0xdc),
                    shift ? 584 : 568,
                    false,
                    rva,
                    operation_failure,
                    mesh)) {
                return false;
            }

            if (!field_array(ctx,
                    object,
                    0xf0 + shift,
                    Count::U32(shift ? 0x114 : 0xe0),
                    72,
                    false,
                    rva,
                    operation_failure,
                    material)) {
                return false;
            }

            if (!field_array(
                    ctx, object, 0x148 + shift, Count::U32(0x144 + shift), 2, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, object, 0x158 + shift, Count::U32(0x154 + shift), 2, false, rva, operation_failure, {})) {
                return false;
            }

            if (!field_array(
                    ctx, object, 0x160 + shift, Count::U32(0x154 + shift), 2, false, rva, operation_failure, {})) {
                return false;
            }

            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(object, 0x170 + shift, read_1, operation_failure, rva)) {
                return false;
            }
            if (read_1 != 0) {
                std::uint32_t n;
                if (!ctx.field<std::uint32_t>(object, 0x16c + shift, n, operation_failure, rva)) {
                    return false;
                }
                const auto bytes =
                    (static_cast<std::uint32_t>(n * std::uint32_t{2} + std::uint32_t{31}) >> 3) & 0xfffffffcu;
                if (!raw(ctx, object, 0x170 + shift, bytes, false, operation_failure, rva)) {
                    return false;
                }
            }

            if (!field_array(ctx,
                    object,
                    0x178 + shift,
                    Count::U32(0x180 + shift),
                    16,
                    false,
                    rva,
                    operation_failure,
                    index_row)) {
                return false;
            }

            if (!field_array(
                    ctx, object, 0x188 + shift, Count::U32(0x190 + shift), 64, false, rva, operation_failure, {})) {
                return false;
            }

            const auto surface_pointer_offset = 0x198 + shift;
            const auto surface_count_offset = 0x194 + shift;
            if (!root1016) {
                return field_array(ctx,
                    object,
                    surface_pointer_offset,
                    Count::U32(surface_count_offset),
                    112,
                    true,
                    rva,
                    operation_failure,
                    layer);
            }

            // MP 01d8bf0c–01d8bf3c 以 128 字节读入原地表行并逐项推进。旧 1016 字节根仍有 112 字节行。
            // 仅在原引用要求读取本地行且计数非零时选择步长。
            if (!auxiliary::deferred_array(ctx,
                    object,
                    surface_pointer_offset,
                    true,
                    rva,
                    [&](Context &ctx, auxiliary::ExtentValue &extent, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!ctx.field(object, surface_count_offset, count, operation_failure, rva)) {
                    return false;
                }
                const std::size_t stride = count != 0 && ctx.alternative(WireLayout::terrain_surface128) ? 128 : 112;
                extent = {count, stride};
                return true;
            },
                    layer,
                    operation_failure)) {
                return false;
            }
            ctx.observe_field(object,
                surface_count_offset,
                {.kind = ObservedField::Kind::unsigned_integer, .width = 4, .reader = rva});
            ctx.set_array_count_source(object, surface_pointer_offset, surface_count_offset, 4, 0);
            return true;
        }
        bool descriptors(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const auto rva = 0x1ed3970;
            if (!field_array(ctx, object, 0, Count::U16(0x1c), 48, false, rva, operation_failure, buffer)) {
                return false;
            }

            if (!field_array(ctx, object, 8, Count::U32(0x18), 8, false, rva, operation_failure, material)) {
                return false;
            }

            return field_array(ctx,
                object,
                0x10,
                Count::U32(0x18),
                ctx.alternative(WireLayout::terrain_root1016) ? 52 : 44,
                false,
                rva,
                operation_failure,
                {});
        }
        bool part(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const bool expanded = object.size == 64;
            if (!field_array(ctx,
                    object,
                    0,
                    Count::U32(expanded ? 0x34 : 0x28),
                    expanded ? 32 : 24,
                    false,
                    0x1ed4c60,
                    operation_failure,
                    part_buffers)) {
                return false;
            }

            for (std::size_t slot = 8; slot < (expanded ? 48u : 40u); slot += 8) {
                if (!ctx.asset_pointer(object, slot, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool descriptor_tail(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return field_array(ctx, object, 0, Count::U16(8), 48, false, 0x1ed63f0, operation_failure, buffer);
        }
        bool tile(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return field_array(ctx, object, 8, Count::U32(0), 8, true, 0x1ed3370, operation_failure, {});
            }, operation_failure);
        }
        bool sample_row(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return field_array(ctx, object, 0x20, Count::U64(0x18), 12, false, 0x1ed55f0, operation_failure, {});
        }
        bool terrain_buffer_rows(Context &c, View row, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(row, 8, read_1, operation_failure, 0x1f4ae40)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(row, 12, read_2, operation_failure, 0x1f4ae40)) {
                return false;
            }
            const auto count = static_cast<std::uint32_t>(read_1 * read_2);
            return field_array(c,
                row,
                24,
                Count::Fixed(count),
                32,
                false,
                0x1f4ae40,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(row, 8, 16, read_1, operation_failure, 0x1e718c0)) {
                    return false;
                }
                return buffer(c, read_1, operation_failure);
            });
        }
        bool expanded_terrain_body(Context &c, View v, bool root1016, diagnostics::Failure &operation_failure) {
            constexpr auto rva = 0x1f4c4b0;
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, 0x18, 472, read_1, operation_failure, 0x1f49ea0)) {
                    return false;
                }
                if (!chunks(c, read_1, root1016, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 0x1f0, 32, read_2, operation_failure, 0x1f49b50)) {
                    return false;
                }
                if (!descriptors(c, read_2, operation_failure)) {
                    return false;
                }

                if (!field_array(c, v, 0x218, Count::U32(0x214), 64, false, rva, operation_failure, part)) {
                    return false;
                }

                if (!field_array(c, v, 0x240, Count::U32(0x238), 8, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!field_array(c, v, 0x248, Count::U32(0x250), 2, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!field_array(c, v, 0x258, Count::U32(0x254), 32, false, rva, operation_failure, {})) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!c.subview(v, 0x268, 16, read_3, operation_failure, 0x1f4cf40)) {
                    return false;
                }
                if (!descriptor_tail(c, read_3, operation_failure)) {
                    return false;
                }

                if (!field_array(c, v, 0x280, Count::U32(0x278), 8, true, rva, operation_failure, material)) {
                    return false;
                }

                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(v, 0x288, read_2, operation_failure, rva)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint32_t read_1;
                        if (!c.field<std::uint32_t>(v, 0x278, read_1, operation_failure, rva)) {
                            return false;
                        }
                        if (!raw(c,
                                v,
                                0x288,
                                static_cast<std::uint32_t>(read_1 * std::uint32_t{80}),
                                false,
                                operation_failure,
                                rva)) {
                            return false;
                        }
                    }

                    return true;
                }, operation_failure)) {
                    return false;
                }

                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return field_array(c, v, 0x290, Count::U32(0x278), 4, false, rva, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }

                if (!field_array(c, v, 0x2a0, Count::U32(0x298), 8, true, rva, operation_failure, volumetric)) {
                    return false;
                }

                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(v, 0x2a8, read_2, operation_failure, rva)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint32_t read_1;
                        if (!c.field<std::uint32_t>(v, 0x298, read_1, operation_failure, rva)) {
                            return false;
                        }
                        if (!raw(c,
                                v,
                                0x2a8,
                                static_cast<std::uint32_t>(read_1 * std::uint32_t{8}),
                                false,
                                operation_failure,
                                rva)) {
                            return false;
                        }
                    }

                    return true;
                }, operation_failure)) {
                    return false;
                }

                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return field_array(c, v, 0x2b0, Count::U32(0x298), 4, false, rva, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }

                if (!field_array(c, v, 0x300, Count::U32(0x2f8), 8, true, rva, operation_failure, image)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!c.subview(v, 0x308, 24, read_4, operation_failure, 0x1f49510)) {
                    return false;
                }
                if (!tile(c, read_4, operation_failure)) {
                    return false;
                }

                if (!field_array(c, v, 0x328, Count::U64(0x320), 40, false, rva, operation_failure, sample_row)) {
                    return false;
                }

                if (!field_array(c, v, 0x338, Count::U32(0x330), 32, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!field_array(
                        c, v, 0x3a8, Count::U32(0x3a0), 40, false, rva, operation_failure, terrain_buffer_rows)) {
                    return false;
                }

                if (!field_array(c, v, 0x3c0, Count::U32(0x3b8), 28, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!c.asset_pointer(v, 0x3c8, 14, 0x1e29540, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(v, 0x3e8, 14, 0x1e29540, operation_failure);
            }, operation_failure);
        }
        bool terrain_body(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const auto rva = 0x1ed5aa0;
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(object, 0x18, 416, read_1, operation_failure, 0x1ed3c90)) {
                    return false;
                }
                if (!chunks(ctx, read_1, false, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!ctx.subview(object, 0x1b8, 32, read_2, operation_failure, 0x1ed3970)) {
                    return false;
                }
                if (!descriptors(ctx, read_2, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x1e0, Count::U32(0x1dc), 48, false, rva, operation_failure, part)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x1e8, Count::U32(0x1f0), 2, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!field_array(ctx, object, 0x1f8, Count::U32(0x1f4), 32, false, rva, operation_failure, {})) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!ctx.subview(object, 0x208, 16, read_3, operation_failure, 0x1ed63f0)) {
                    return false;
                }
                if (!descriptor_tail(ctx, read_3, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x220, Count::U32(0x218), 8, true, rva, operation_failure, material)) {
                    return false;
                }

                if (!ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_1;
                    if (!ctx.field<std::uint64_t>(object, 0x228, read_1, operation_failure, rva)) {
                        return false;
                    }
                    if (read_1 != 0) {
                        std::uint32_t n;
                        if (!ctx.field<std::uint32_t>(object, 0x218, n, operation_failure, rva)) {
                            return false;
                        }
                        if (!raw(ctx,
                                object,
                                0x228,
                                static_cast<std::uint32_t>(n * std::uint32_t{80}),
                                false,
                                operation_failure,
                                rva)) {
                            return false;
                        }
                    }

                    return true;
                }, operation_failure)) {
                    return false;
                }

                if (!ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    return field_array(ctx, object, 0x230, Count::U32(0x218), 4, false, rva, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x240, Count::U32(0x238), 8, true, rva, operation_failure, volumetric)) {
                    return false;
                }

                if (!ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    std::uint64_t read_1;
                    if (!ctx.field<std::uint64_t>(object, 0x248, read_1, operation_failure, rva)) {
                        return false;
                    }
                    if (read_1 != 0) {
                        std::uint32_t n;
                        if (!ctx.field<std::uint32_t>(object, 0x238, n, operation_failure, rva)) {
                            return false;
                        }
                        if (!raw(ctx,
                                object,
                                0x248,
                                static_cast<std::uint32_t>(n * std::uint32_t{8}),
                                false,
                                operation_failure,
                                rva)) {
                            return false;
                        }
                    }

                    return true;
                }, operation_failure)) {
                    return false;
                }

                if (!ctx.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                    return field_array(ctx, object, 0x250, Count::U32(0x238), 4, false, rva, operation_failure, {});
                }, operation_failure)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x2a0, Count::U32(0x298), 8, true, rva, operation_failure, image)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!ctx.subview(object, 0x2a8, 24, read_4, operation_failure, 0x1ed3370)) {
                    return false;
                }
                if (!tile(ctx, read_4, operation_failure)) {
                    return false;
                }

                if (!field_array(
                        ctx, object, 0x2c8, Count::U64(0x2c0), 40, false, rva, operation_failure, sample_row)) {
                    return false;
                }

                if (!field_array(ctx, object, 0x2d8, Count::U32(0x2d0), 32, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!field_array(ctx, object, 0x350, Count::U32(0x348), 28, false, rva, operation_failure, {})) {
                    return false;
                }
                if (!ctx.asset_pointer(object, 0x358, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                return ctx.asset_pointer(object, 0x378, 14, 0x1dc1680, operation_failure);
            }, operation_failure);
        }
    } // namespace
    bool walk_terrain(Context &c, diagnostics::Failure &operation_failure) {
        const bool root1016 = c.alternative(WireLayout::terrain_root1016);
        const bool expanded = root1016 || c.alternative(WireLayout::terrain);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(root1016 ? 1016 : expanded ? 1008 : 896, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (recurse) {
            if (expanded) {
                // MP117 的实证根在共享主体前多出 8 字节；完整根仍用于身份核验。
                // +0x20 的 472B、+0x1f8 的 32B、+0x270 的 16B 和 +0x310 的 24B
                // 均借用根内字段，不能再从物理流读取这些头。
                View body = v;
                if (root1016 && !c.subview(v, 8, 1008, body, operation_failure, 0x1f4c4b0)) {
                    return false;
                }
                if (!expanded_terrain_body(c, body, root1016, operation_failure)) {
                    return false;
                }

            } else if (!terrain_body(c, v, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
