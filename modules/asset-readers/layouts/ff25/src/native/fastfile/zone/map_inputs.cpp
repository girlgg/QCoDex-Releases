// Literal map prerequisites from frozen names/world/reader.rs.
#include "auxiliary.hpp"
#include "field_arrays.hpp"
#include "variant_buffers.hpp"
#include "tables.hpp"
#include <tuple>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        /// @brief MP 1CE0E60 的 72 B 根先处理两枚图像槽，再处理两枚独立字符串槽。
        bool map_circle_template(Context &context, View root, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1ce0e60;
            return context.with_stream(15, [&](Context &source, diagnostics::Failure &issue) {
                return source.asset_pointer(root, 8, image_kind, reader, issue) &&
                    source.asset_pointer(root, 16, image_kind, reader, issue) &&
                    string_field(source, root, 24, reader, issue) && string_field(source, root, 32, reader, issue);
            }, failure);
        }
        using ExtentValue = auxiliary::ExtentValue;
        using Extent = auxiliary::Extent;
        using field_arrays::Count;
        using field_arrays::field_array;
        bool map_array(Context &c,
            View v,
            std::size_t at,
            bool gate,
            std::uint32_t rva,
            const Extent &extent,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            return auxiliary::deferred_array(c, v, at, gate, rva, extent, child, operation_failure);
        }
        bool counted(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            return auxiliary::counted(c, v, at, count_at, stride, gate, rva, operation_failure, child);
        }
        bool fixed(Context &c,
            View v,
            std::size_t at,
            std::size_t size,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child) {
            return map_array(c,
                v,
                at,
                gate,
                rva,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, size};
                return true;
            },
                operation_failure,
                child);
        }
        bool signed_count(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            return auxiliary::signed_list(c, v, at, count_at, stride, rva, child, operation_failure);
        }
        bool script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, 0x24da830)) {
                return false;
            }
            const auto offset = c.cursor;
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, at)) {
                return false;
            }
            if (c.data.native) {
                c.edit(c.data.map_script_fields, {v.allocation, v.offset + at}) = {read_1, read_2, offset};
            }
            return true;
        }
        bool text(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return string_field(c, v, at, rva, operation_failure);
        }
        bool no_children(Context &, View, diagnostics::Failure &operation_failure) {
            return true;
        }
        // The frozen Context supports the normal cold Load_XFile phase only. Its
        // source-proven mode1 predicate is false; no gameplay writer is modeled.
        bool current_cold_load_predicate(const Context &) {
            return false;
        }
        bool nav_desc40(Context &c, View v, diagnostics::Failure &operation_failure) {
            return auxiliary::signed32(c, v, 0, 8, 16, 0x1f2dce0, {}, operation_failure);
        }
        bool body_1f2e110(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script(c, v, 0, operation_failure)) {
                return false;
            }

            if (!signed_count(c, v, 0x58, 0xc, 1, 0x1f2e110, operation_failure)) {
                return false;
            }

            return map_array(c,
                v,
                0x60,
                false,
                0x1f2e110,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t active;
                if (!c.field<std::uint8_t>(v, 0x54, active, operation_failure, 0x1f2e110)) {
                    return false;
                }
                std::size_t n = 0;
                if (active == 1) {
                    std::int32_t count;
                    if (!c.field<std::int32_t>(v, 0xc, count, operation_failure, 0x1f2e110)) {
                        return false;
                    }
                    n = static_cast<std::size_t>(static_cast<std::int64_t>(count));
                }
                operation_output = ExtentValue{n, 1};
                return true;
            },
                operation_failure,
                {});
        }
        bool tac_bits(Context &c, View v, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                8,
                false,
                0x1ee0a20,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0, read_1, operation_failure, 0x1ee0a20)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 4, read_2, operation_failure, 0x1ee0a20)) {
                    return false;
                }
                const auto begin = read_1, end = read_2;
                operation_output = ExtentValue{
                    static_cast<std::uint32_t>((static_cast<std::uint32_t>(end - begin) >> 3) + std::uint32_t{1}), 1};
                return true;
            },
                operation_failure,
                {});
        }
        bool tac_positions(Context &c, View v, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                8,
                false,
                0x1ee04d0,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0, read_1, operation_failure, 0x1ee04d0)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 4, read_2, operation_failure, 0x1ee04d0)) {
                    return false;
                }
                const auto begin = read_1, end = read_2;
                operation_output =
                    ExtentValue{static_cast<std::uint32_t>(
                                    static_cast<std::uint32_t>(end - begin) * std::uint32_t{24} + std::uint32_t{24}),
                        1};
                return true;
            },
                operation_failure,
                {});
        }
        bool body_1ee16e0(Context &, View, diagnostics::Failure &operation_failure);
        bool aimarkup_row(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1dd21b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1dd24e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1de7610(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e060c0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e06650(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e067e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e06e50(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e07190(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e07470(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e31880(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool spawn_rows72(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e76680(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e77200(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e776b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e8d070(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e8db60(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e8dc60(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e8dd90(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e8de90(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e9f670(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ed1840(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ee0c10(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ee0f80(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ee1440(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ef2b60(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ef2df0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ef5a90(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ef5d20(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ef5f10(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1f2d730(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1f2dbb0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1f2ea50(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool buffer_pointer(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool collision_planes(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool nav_desc16(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool nav_raw16(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool nav_raw32(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool nav_script76(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool path_script_pair(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool path_tree_pointer(Context &ctx, View object, std::size_t slot, diagnostics::Failure &operation_failure);
        bool script_zero(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool spawn_script(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool tac_axis(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool tac_group(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool tac_position_group(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool text_row(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool aimarkup_row(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0x60, 0x68, 24, 0x1dd23c0, operation_failure, {});
        }
        bool body_1dd21b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!counted(ctx, object, 0x10, 8, 112, false, 0x1dd21b0, operation_failure, aimarkup_row)) {
                    return false;
                }

                if (!counted(ctx, object, 0x20, 0x18, 136, false, 0x1dd21b0, operation_failure, {})) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(object, 0x28, 176, read_1, operation_failure, 0x1dd21b0)) {
                    return false;
                }
                return body_1dd24e0(ctx, read_1, operation_failure);
            }, operation_failure);
        }
        bool body_1dd24e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0, 16, read_1, operation_failure, 0x1dd24e0)) {
                return false;
            }
            if (!body_1de7610(ctx, read_1, operation_failure)) {
                return false;
            }

            for (const auto [slot, count_at, stride] : {
                     std::tuple{0x18, 0x10, 4},
                     std::tuple{0x20, 0x10, 4},
                     std::tuple{0x30, 0x28, 4},
                     std::tuple{0x40, 0x38, 36},
                 }) {
                if (!counted(ctx, object, slot, count_at, stride, false, 0x1dd24e0, operation_failure, {})) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, 0x48, 32, read_2, operation_failure, 0x1dd24e0)) {
                return false;
            }
            if (!body_1e9f670(ctx, read_2, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!ctx.subview(object, 0x68, 48, read_3, operation_failure, 0x1dd24e0)) {
                return false;
            }
            if (!body_1e776b0(ctx, read_3, operation_failure)) {
                return false;
            }

            return counted(ctx, object, 0xa0, 0x98, 80, false, 0x1dd24e0, operation_failure, {});
        }
        bool body_1de7610(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0, 8, 4, 0x1de7610, operation_failure, script_zero);
        }
        bool body_1e060c0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 8, 0, 16, false, 0x1e060c0, operation_failure, {})) {
                return false;
            }

            return counted(ctx, object, 16, 0, 2, false, 0x1e060c0, operation_failure, {});
        }
        bool body_1e06650(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return fixed(ctx,
                    object,
                    8,
                    ctx.alternative(WireLayout::com_map_body520) ? 520 : 504,
                    false,
                    0x1e06650,
                    operation_failure,
                    body_1e067e0);
            }, operation_failure);
        }
        bool body_1e067e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const bool descriptors = object.size == 520;
            const auto tail = [descriptors](std::size_t at) {
                return descriptors ? at + 16 : at;
            };
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x20, 16, read_1, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!read_buffer(ctx, read_1, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, 0x30, 40, read_2, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!body_1e07190(ctx, read_2, operation_failure)) {
                return false;
            }

            if (descriptors) {
                // MP455 1C81400：u64 计数的 16B 描述符，逐行再消费其 Gobo 槽。
                if (!field_array(ctx,
                        object,
                        0x60,
                        Count::U64(0x58),
                        16,
                        false,
                        0x1c81400,
                        operation_failure,
                        [](Context &ctx, View row, diagnostics::Failure &failure) {
                    return field_array(ctx,
                        row,
                        8,
                        Count::U64(0),
                        8,
                        false,
                        0x1c81400,
                        failure,
                        [](Context &ctx, View slot, diagnostics::Failure &failure) {
                        return ctx.asset_pointer(slot, 0, 309, 0x1cabd40, failure);
                    });
                })) {
                    return false;
                }
            }
            const auto light_record = [descriptors](Context &source, View row, diagnostics::Failure &failure) {
                return read_map_light_record(source, row, descriptors, failure);
            };
            if (!counted(ctx, object, tail(0x60), tail(0x5c), 280, false, 0x1e067e0, operation_failure, light_record)) {
                return false;
            }

            if (!counted(ctx, object, tail(0x68), tail(0x5c), 32, false, 0x1e067e0, operation_failure, body_1e31880)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!ctx.subview(object, tail(0x70), 112, read_3, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!body_1e07470(ctx, read_3, operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, tail(0xe0), tail(0x5c), 280, false, 0x1e067e0, operation_failure, light_record)) {
                return false;
            }

            if (!counted(ctx, object, tail(0xe8), tail(0x5c), 2, false, 0x1e067e0, operation_failure, {})) {
                return false;
            }
            ctx.describe_field(object, tail(0x5c), "light_record_count");
            ctx.describe_field(object, tail(0x60), "light_records_0", "light_record_count");
            ctx.describe_field(object, tail(0xe0), "light_records_1", "light_record_count");
            ctx.describe_field(object, tail(0xe8), "light_record_ids", "light_record_count");

            if (!map_array(ctx,
                    object,
                    tail(0x100),
                    false,
                    0x1e067e0,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(object, tail(0x58), read_1, operation_failure, 0x1e067e0)) {
                    return false;
                }
                operation_output =
                    ExtentValue{((static_cast<std::uint32_t>(read_1 + std::uint32_t{31}) >> 2) & 0xfffffff8), 1};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!counted(ctx, object, tail(0x120), tail(0x118), 2, false, 0x1e067e0, operation_failure, {})) {
                return false;
            }

            if (!text(ctx, object, tail(0x130), 0x1e067e0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!ctx.subview(object, tail(0x138), 32, read_4, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!body_1e06e50(ctx, read_4, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
            if (!ctx.subview(object, tail(0x158), 24, read_5, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!body_1e060c0(ctx, read_5, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
            if (!ctx.subview(object, tail(0x170), 24, read_6, operation_failure, 0x1e067e0)) {
                return false;
            }
            if (!body_1e060c0(ctx, read_6, operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, tail(0x190), tail(0x188), 2, false, 0x1e067e0, operation_failure, {})) {
                return false;
            }

            if (!counted(ctx, object, tail(0x1a0), tail(0x19c), 8, false, 0x1e067e0, operation_failure, text_row)) {
                return false;
            }

            if (!counted(ctx, object, tail(0x1e0), tail(0x1d8), 4, false, 0x1e067e0, operation_failure, {})) {
                return false;
            }

            return ctx.asset_pointer(object, tail(0x1f0), 407, 0x1e07b90, operation_failure);
        }
        bool body_1e06e50(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at, stride] : {std::tuple{8, 0, 20}, std::tuple{24, 16, 2}}) {
                if (!map_array(ctx,
                        object,
                        slot,
                        false,
                        0x1e06e50,
                        [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint64_t read_1;
                    if (!ctx.field<std::uint64_t>(object, count_at, read_1, operation_failure, 0x1e06e50)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, stride};
                    return true;
                },
                        operation_failure,
                        {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e07190(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 0, 0x10, 16, false, 0x1e07190, operation_failure, read_buffer)) {
                return false;
            }

            if (!counted(ctx, object, 8, 0x10, 28, false, 0x1e07190, operation_failure, {})) {
                return false;
            }

            return map_array(ctx,
                object,
                0x18,
                false,
                0x1e07190,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(object, 0x14, read_1, operation_failure, 0x1e07190)) {
                    return false;
                }
                operation_output = ExtentValue{static_cast<std::uint32_t>(read_1 * std::uint32_t(2)), 4};
                return true;
            },
                operation_failure,
                {});
        }
        bool body_1e07470(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at, stride] : {
                     std::tuple{0x10, 0, 4},
                     std::tuple{0x18, 0, 4},
                     std::tuple{0x20, 0, 2},
                     std::tuple{0x28, 0, 2},
                     std::tuple{0x30, 0, 24},
                     std::tuple{0x38, 0, 4},
                     std::tuple{0x40, 0, 4},
                     std::tuple{0x48, 0, 2},
                     std::tuple{0x50, 0, 2},
                     std::tuple{0x58, 0, 24},
                     std::tuple{0x60, 4, 2},
                     std::tuple{0x68, 8, 8},
                 }) {
                if (!counted(ctx, object, slot, count_at, stride, false, 0x1e07470, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e31880(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto [slot, at, stride] : {std::tuple{8, 0, 16}, std::tuple{16, 1, 1}, std::tuple{24, 2, 12}}) {
                if (!map_array(ctx,
                        object,
                        slot,
                        false,
                        0x1e31880,
                        [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint8_t read_1;
                    if (!ctx.field<std::uint8_t>(object, at, read_1, operation_failure, 0x1e31880)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, stride};
                    return true;
                },
                        operation_failure,
                        {})) {
                    return false;
                }
            }

            return true;
        }
        /// @brief 从24B根的+8内嵌描述取得u16数量；逐72B记录保留伴随读值和16B附加字段。
        bool spawn_rows72(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return map_array(ctx,
                object,
                8,
                false,
                0x1e66c10,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!ctx.field<std::uint16_t>(object, 0, read_1, operation_failure, 0x1e66c10)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 72};
                return true;
            },
                operation_failure,
                body_1ed1840);
        }
        bool body_1e76680(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!signed_count(ctx, object, 0x10, 0xc, 104, 0x1e76680, operation_failure, body_1f2e110)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x20, 0x18, 16, 0x1e76680, operation_failure, nav_desc16)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x28, 0x18, 16, 0x1e76680, operation_failure, {})) {
                    return false;
                }
                if (!signed_count(ctx, object, 0x38, 0x30, 32, 0x1e76680, operation_failure, nav_raw32)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x48, 0x40, 56, 0x1e76680, operation_failure, body_1f2dbb0)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x58, 0x50, 76, 0x1e76680, operation_failure, nav_script76)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x68, 0x60, 12, 0x1e76680, operation_failure, {})) {
                    return false;
                }
                if (!signed_count(ctx, object, 0x78, 0x70, 36, 0x1e76680, operation_failure, {})) {
                    return false;
                }
                if (!signed_count(ctx, object, 0x88, 0x80, 16, 0x1e76680, operation_failure, nav_raw16)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0xb0, 0xa8, 56, 0x1e76680, operation_failure, {})) {
                    return false;
                }
                return fixed(ctx, object, 0xb8, 48, false, 0x1e76680, operation_failure, body_1e77200);
            }, operation_failure);
        }
        bool body_1e77200(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!signed_count(ctx, object, 8, 0, 40, 0x1e77200, operation_failure, {})) {
                return false;
            }

            if (!signed_count(ctx, object, 0x18, 0x10, 48, 0x1e77200, operation_failure, body_1f2d730)) {
                return false;
            }

            return signed_count(ctx, object, 0x28, 0x20, 40, 0x1e77200, operation_failure, {});
        }
        bool body_1e776b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto [slot, count_at, stride] :
                {std::tuple{8, 0, 1}, std::tuple{0x18, 0x10, 4}, std::tuple{0x28, 0x20, 2}}) {
                if (!counted(ctx, object, slot, count_at, stride, false, 0x1e776b0, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e8d070(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!counted(ctx, object, 0x10, 8, 128, false, 0x1e8d070, operation_failure, body_1f2ea50)) {
                    return false;
                }

                if (!counted(ctx, object, 0x20, 0x18, 128, false, 0x1e8d070, operation_failure, body_1f2ea50)) {
                    return false;
                }

                if (!counted(ctx, object, 0x40, 0x48, 8, false, 0x1e8d070, operation_failure, path_script_pair)) {
                    return false;
                }

                if (!counted(ctx, object, 0x50, 0x58, 16, false, 0x1e8d070, operation_failure, body_1e8db60)) {
                    return false;
                }

                if (!fixed(ctx, object, 0x60, 24, false, 0x1e8d070, operation_failure, body_1e8dc60)) {
                    return false;
                }

                if (!fixed(ctx, object, 0x68, 24, false, 0x1e8d070, operation_failure, body_1e8dc60)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x78, 0x70, 16, 0x1e8d070, operation_failure, body_1e8dd90)) {
                    return false;
                }

                if (!signed_count(ctx, object, 0x90, 0x98, 4, 0x1e8d070, operation_failure, {})) {
                    return false;
                }
                return signed_count(ctx, object, 0xa0, 0xa8, 24, 0x1e8d070, operation_failure, body_1e8de90);
            }, operation_failure);
        }
        bool body_1e8db60(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return counted(ctx, object, 0, 8, 4, false, 0x1e8db60, operation_failure, {});
        }
        bool body_1e8dc60(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            std::int32_t read_1;
            if (!ctx.field<std::int32_t>(object, 0, read_1, operation_failure, 0x1e8dc60)) {
                return false;
            }
            if (read_1 < 0) {
                if (!signed_count(ctx, object, 16, 8, 4, 0x1e8dc60, operation_failure, {})) {
                    return false;
                }

            } else {
                if (!path_tree_pointer(ctx, object, 8, operation_failure)) {
                    return false;
                }

                if (!path_tree_pointer(ctx, object, 16, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e8dd90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return fixed(ctx, object, 8, 24, false, 0x1e8dd90, operation_failure, body_1e8dc60);
        }
        bool body_1e8de90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 8, 16, 4, 0x1e8de90, operation_failure, {});
        }
        bool body_1e9f670(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 8, 4, 2, false, 0x1e9f670, operation_failure, {})) {
                return false;
            }

            return counted(ctx, object, 0x18, 0x10, 1, false, 0x1e9f670, operation_failure, {});
        }
        bool body_1ed1840(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto slot : {4, 8, 12}) {
                if (!script(ctx, object, slot, operation_failure)) {
                    return false;
                }
            }
            return counted(ctx, object, 0x40, 0x34, 16, false, 0x1ed1840, operation_failure, spawn_script);
        }
        bool body_1ee0c10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 8, 0, 4, false, 0x1ee0c10, operation_failure, {})) {
                return false;
            }

            if (!counted(ctx, object, 0x18, 0x10, 1, false, 0x1ee0c10, operation_failure, {})) {
                return false;
            }

            if (!map_array(ctx,
                    object,
                    0x20,
                    false,
                    0x1ee0c10,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(object, 0, read_1, operation_failure, 0x1ee0c10)) {
                    return false;
                }
                operation_output = ExtentValue{(static_cast<std::uint32_t>(read_1 + std::uint32_t{7}) >> 3), 1};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!counted(ctx, object, 0x28, 0, 4, false, 0x1ee0c10, operation_failure, {})) {
                return false;
            }

            if (!counted(ctx, object, 0x38, 0x30, 8, false, 0x1ee0c10, operation_failure, {})) {
                return false;
            }

            return counted(ctx, object, 0x40, 0, 4, false, 0x1ee0c10, operation_failure, {});
        }
        bool body_1ee0f80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 8, 0, 16, false, 0x1ee0f80, operation_failure, tac_axis)) {
                return false;
            }

            return counted(ctx, object, 0x18, 0x10, 16, false, 0x1ee0f80, operation_failure, tac_group);
        }
        bool body_1ee1440(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            constexpr auto reader = 0x1ee1440;
            std::uint64_t owner;
            std::int32_t count;
            if (!ctx.field<std::uint64_t>(object, 8, owner, operation_failure, reader) ||
                !ctx.field<std::int32_t>(object, 16, count, operation_failure, reader)) {
                return false;
            }
            const auto stride = owner && count > 0 ? (ctx.alternative(WireLayout::tacgraph_rows176) ? 176u : 136u) : 0u;
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return field_array(
                    ctx, object, 8, Count::I32(16), stride, false, reader, operation_failure, body_1ee16e0, 8);
            }, operation_failure);
        }
        bool body_1ef2b60(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return counted(ctx,
                    object,
                    0x38,
                    0x34,
                    object.size == 80 ? 80 : 56,
                    false,
                    0x1ef2b60,
                    operation_failure,
                    body_1ef2df0);
            }, operation_failure);
        }
        bool body_1ef2df0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!counted(ctx, object, 0x18, 0x10, 8, false, 0x1ef2df0, operation_failure, buffer_pointer)) {
                return false;
            }

            if (!fixed(ctx, object, 0x20, 40, true, 0x1ef2df0, operation_failure, read_variant_buffer)) {
                return false;
            }

            if (!counted(ctx, object, 0x28, 0x10, 2, false, 0x1ef2df0, operation_failure, {})) {
                return false;
            }

            if (!counted(ctx, object, 0x30, 0x10, 2, false, 0x1ef2df0, operation_failure, {})) {
                return false;
            }

            if (object.size == 80) {
                if (!counted(ctx,
                        object,
                        0x40,
                        0x38,
                        24,
                        false,
                        0x1f6b870,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(row, 0, 16, read_1, operation_failure, 0x1e718c0)) {
                        return false;
                    }
                    return read_buffer(c, read_1, operation_failure);
                })) {
                    return false;
                }

                if (!counted(ctx, object, 0x48, 0x38, 2, false, 0x1f6b870, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool body_1ef5a90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return counted(ctx, object, 0x40, 0x3c, 32, false, 0x1ef5a90, operation_failure, body_1ef5f10);
            }, operation_failure);
        }
        bool body_1ef5d20(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!fixed(ctx, object, 0, 40, true, 0x1ef5d20, operation_failure, read_variant_buffer)) {
                return false;
            }

            return fixed(ctx, object, 8, 40, true, 0x1ef5d20, operation_failure, read_variant_buffer);
        }
        bool body_1ef5f10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return counted(ctx, object, 0x18, 0x10, 16, false, 0x1ef5f10, operation_failure, body_1ef5d20);
        }
        bool body_1f2d730(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!signed_count(ctx, object, 0, 0x10, 6, 0x1f2d730, operation_failure, {})) {
                return false;
            }

            return signed_count(ctx, object, 8, 0x14, 12, 0x1f2d730, operation_failure, {});
        }
        bool body_1f2dbb0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!signed_count(ctx, object, 0, 8, 16, 0x1f2dbb0, operation_failure, {})) {
                return false;
            }

            for (const auto slot : {0x18, 0x1c, 0x20, 0x24}) {
                if (!script(ctx, object, slot, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool body_1f2ea50(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto slot : {4, 8, 12, 16, 20, 24}) {
                if (!script(ctx, object, slot, operation_failure)) {
                    return false;
                }
            }
            if (!current_cold_load_predicate(ctx)) {
                if (!script(ctx, object, 0x38, operation_failure)) {
                    return false;
                }

            } else {
                current_cold_load_predicate(ctx);
            }
            return map_array(ctx,
                object,
                0x50,
                false,
                0x1f2ea50,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!ctx.field<std::uint16_t>(object, 0x58, read_1, operation_failure, 0x1f2ea50)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 12};
                return true;
            },
                operation_failure,
                {});
        }
        bool buffer_pointer(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return fixed(ctx, object, 0, 40, true, 0x1ed4b00, operation_failure, read_variant_buffer);
        }
        bool collision_planes(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 0x10, 0x20}) {
                if (!ctx.asset_pointer(object, at, 136, 0x1dd94d0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool nav_desc16(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0, 8, 40, 0x1e76d60, operation_failure, nav_desc40);
        }
        bool nav_raw16(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0, 8, 36, 0x1e77060, operation_failure, {});
        }
        bool nav_raw32(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0, 8, 16, 0x1e76e60, operation_failure, {});
        }
        bool nav_script76(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto slot : {0x30, 0x34, 0x38}) {
                if (!script(ctx, object, slot, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool path_script_pair(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!script(ctx, object, 0, operation_failure)) {
                return false;
            }

            return script(ctx, object, 4, operation_failure);
        }
        bool path_tree_pointer(Context &ctx, View object, std::size_t slot, diagnostics::Failure &operation_failure) {
            std::uint64_t read_1;
            if (!ctx.field<std::uint64_t>(object, slot, read_1, operation_failure, 0x1f2f360)) {
                return false;
            }
            if (read_1 == 0) {
                return true;
            }

            return ctx.with_recursion(0x1f2f360, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                return fixed(ctx, object, slot, 24, false, 0x1f2f360, operation_failure, body_1e8dc60);
            }, operation_failure);
        }
        bool script_zero(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return script(ctx, object, 0, operation_failure);
        }
        bool spawn_script(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return script(ctx, object, 8, operation_failure);
        }
        bool tac_axis(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return signed_count(ctx, object, 0, 8, 16, 0x1ee01d0, operation_failure, tac_bits);
        }
        bool tac_group(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return counted(ctx, object, 8, 0, 16, false, 0x1ee02d0, operation_failure, tac_axis);
        }
        bool tac_position_group(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return counted(ctx, object, 8, 0, 16, false, 0x1ee05e0, operation_failure, tac_positions);
        }
        bool text_row(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return text(ctx, object, 0, 0x1e07a10, operation_failure);
        }
        bool body_1ee16e0(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto reader = 0x1ee16e0;
            const bool expanded = v.size == 176;
            const std::size_t tail = expanded ? 0x28 : 0;
            if (!field_array(c, v, 0, Count::U32(8), 44, false, reader, operation_failure, {}, 4)) {
                return false;
            }

            if (!fixed(c, v, 0x10, 32, true, 0x1ee16e0, operation_failure, body_1ee0f80)) {
                return false;
            }

            if (!fixed(c, v, 0x18, 72, true, 0x1ee16e0, operation_failure, body_1ee0c10)) {
                return false;
            }

            if (!field_array(c, v, 0x20, Count::U32(0x28), 32, false, reader, operation_failure, {}, 4)) {
                return false;
            }

            if (!script(c, v, 0x2c, operation_failure)) {
                return false;
            }

            if (!field_array(c, v, 0x40, Count::U32(0x3c), 1, false, reader, operation_failure, {}, 1)) {
                return false;
            }

            const auto groups = expanded ? Count::U32(0x48) : Count::I32(0x48);
            if (!field_array(c, v, 0x50, groups, 16, false, reader, operation_failure, tac_position_group, 8)) {
                return false;
            }

            if (!field_array(c, v, 0x68 + tail, Count::I32(0x60 + tail), 4, false, reader, operation_failure, {}, 4)) {
                return false;
            }

            for (const auto at : {0x70, 0x78, 0x80}) {
                if (!map_array(c,
                        v,
                        at + tail,
                        false,
                        0x1ee16e0,
                        [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(v, 0x64 + tail, read_1, operation_failure, 0x1ee16e0)) {
                        return false;
                    }
                    std::uint32_t read_2;
                    if (!c.field<std::uint32_t>(v, 8, read_2, operation_failure, 0x1ee16e0)) {
                        return false;
                    }
                    const auto a = read_1, b = read_2;
                    auto n = static_cast<std::uint32_t>(a * b);
                    if (at == 0x78) {
                        std::uint8_t read_3;
                        if (!c.field<std::uint8_t>(v, 0x3a, read_3, operation_failure, 0x1ee16e0)) {
                            return false;
                        }
                        n = static_cast<std::uint32_t>(n * read_3);
                    }
                    operation_output = ExtentValue{n, 2};
                    return true;
                },
                        operation_failure,
                        {})) {
                    return false;
                }
            }

            return true;
        }
        // Complete entity physical recipes; ordered native child reads remain source-local.
        bool entity_1e6abf0_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed39c0_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f441c0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f6feb0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f71e00(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1e51770(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1e51af0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ecf870(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed3290(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed3560(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed3010(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f44560(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f44d60(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f22900(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f48a20(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f22ae0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f22f90(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f236c0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f23bd0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ec6d40(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ec6c40_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ec6a40_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f44e90_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f16130(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f26380(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f46880(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f475b0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f46ce0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed2b30(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ee04b0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1e803c0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f46780_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f47210(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f70470_row(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f70940(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1f70b10(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1eabf70(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1e95280(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed3c70(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1ed15a0(Context &, View, View, diagnostics::Failure &operation_failure);
        bool entity_1e6abf0_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                40,
                false,
                0x1e6abf0,
                [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 28};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1ed39c0_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c, v, 24, 20, 24, true, 0x1ed39c0, operation_failure, {});
        }
        bool entity_1f441c0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 16, 8, false, 0x1f441c0, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 8, 16, 24, true, 0x1f441c0, operation_failure, {});
        }
        bool entity_1f6feb0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 56, 3, true, 0x1f6feb0, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 8, 60, 1, true, 0x1f6feb0, operation_failure, {});
        }
        bool entity_1f71e00(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!text(c, v, 0, 0x1f71e00, operation_failure)) {
                return false;
            }

            return counted(c, v, 40, 32, 36, false, 0x1f71e00, operation_failure, {});
        }
        bool entity_1e51770(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    8,
                    false,
                    0x1e51770,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 16, read_1, operation_failure, 0x1e51770)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 32};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 8, operation_failure);
            })) {
                return false;
            }

            return map_array(c,
                v,
                0,
                false,
                0x1e51770,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 18, read_1, operation_failure, 0x1e51770)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 8};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1e51af0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    8,
                    false,
                    0x1e51af0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 0, read_1, operation_failure, 0x1e51af0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 16};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    24,
                    false,
                    0x1e51af0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 16, read_1, operation_failure, 0x1e51af0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 24};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 8, 73, 0x1e52070, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    40,
                    false,
                    0x1e51af0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 32, read_1, operation_failure, 0x1e51af0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 16};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    56,
                    false,
                    0x1e51af0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 48, read_1, operation_failure, 0x1e51af0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 32};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            return map_array(c,
                v,
                72,
                false,
                0x1e51af0,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 64, read_1, operation_failure, 0x1e51af0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 24};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1ecf870(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    8,
                    false,
                    0x1ecf870,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 4, read_1, operation_failure, 0x1ecf870)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 2};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    544,
                    true,
                    0x1ecf870,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 56};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f44560(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    552,
                    true,
                    0x1ecf870,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 56};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f44560(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    560,
                    true,
                    0x1ecf870,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 16};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f44d60(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    568,
                    true,
                    0x1ecf870,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 16};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f44d60(c, row, owner, operation_failure);
            })) {
                return false;
            }

            return counted(c,
                v,
                584,
                592,
                16,
                false,
                0x1ecf870,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6c40_row(c, row, owner, operation_failure);
            });
        }
        bool entity_1ed3290(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    112,
                    0,
                    96,
                    false,
                    0x1ed3290,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f22ae0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 120, 32, read_1, operation_failure, 0x1ed3290)) {
                return false;
            }
            if (!entity_1f22900(c, read_1, owner, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    v,
                    152,
                    160,
                    16,
                    false,
                    0x1ed3290,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6c40_row(c, row, owner, operation_failure);
            })) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 176, 104, read_2, operation_failure, 0x1ed3290)) {
                return false;
            }
            if (!entity_1f22f90(c, read_2, owner, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!c.subview(v, 280, 24, read_3, operation_failure, 0x1ed3290) ||
                !entity_1f23bd0(c, read_3, owner, operation_failure)) {
                return false;
            }

            // MP 0x1ce4b30 在共有24B子头之后调用两次 0x1d36ff0。
            const std::size_t shift = v.size == 384 ? 48 : 0;
            if (shift) {
                for (const auto offset : {0x130u, 0x148u}) {
                    View descriptor;
                    if (!c.subview(v, offset, 24, descriptor, operation_failure, 0x1d36ff0) ||
                        !counted(c, descriptor, 0, 16, 8, false, 0x1d36ff0, operation_failure) ||
                        !fixed(c, descriptor, 8, 24, false, 0x1d36ff0, operation_failure, auxiliary::body_1e01ca0)) {
                        return false;
                    }
                }
            }

            if (!map_array(c,
                    v,
                    304 + shift,
                    false,
                    0x1ed3290,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 312 + shift, read_1, operation_failure, 0x1ed3290)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 44};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            return map_array(c,
                v,
                320 + shift,
                false,
                0x1ed3290,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, shift ? 96u : 64u};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f236c0(c, row, owner, operation_failure);
            });
        }
        bool entity_1ed3560(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    8,
                    false,
                    0x1ed3560,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 0, read_1, operation_failure, 0x1ed3560)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 64};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!counted(c, v, 24, 16, 20, false, 0x1ed3560, operation_failure, {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    40,
                    false,
                    0x1ed3560,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 32, read_1, operation_failure, 0x1ed3560)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 16};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f46780_row(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    56,
                    false,
                    0x1ed3560,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 48, read_1, operation_failure, 0x1ed3560)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 72};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f47210(c, row, v, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    72,
                    false,
                    0x1ed3560,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 64, read_1, operation_failure, 0x1ed3560)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 4};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            return map_array(c,
                v,
                168,
                false,
                0x1ed3560,
                [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 16};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6d40(c, row, owner, operation_failure);
            });
        }
        bool entity_1ed3010(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                8,
                false,
                0x1ed3010,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 0, read_1, operation_failure, 0x1ed3010)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 16};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f48a20(c, row, owner, operation_failure);
            });
        }
        bool entity_1f44560(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    0,
                    true,
                    0x1f44560,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 24};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f441c0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            return counted(c, v, 8, 40, 4, false, 0x1f44560, operation_failure, {});
        }
        bool entity_1f44d60(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c,
                v,
                8,
                0,
                16,
                false,
                0x1f44d60,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f44e90_row(c, row, owner, operation_failure);
            });
        }
        bool entity_1f22900(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, 8, false, 0x1f22900, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 24, 16, 8, false, 0x1f22900, operation_failure, {});
        }
        bool entity_1f48a20(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                8,
                false,
                0x1f48a20,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 0, read_1, operation_failure, 0x1f48a20)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 168};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {8, 12, 16, 20}) {
                    if (!script(c, row, at, operation_failure)) {
                        return false;
                    }
                }
                return true;
            });
        }
        bool entity_1f22ae0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 73, 0x1f22ae0, operation_failure)) {
                return false;
            }

            for (const auto at : {48, 52, 56, 60, 64, 68, 72}) {
                if (!script(c, v, at, operation_failure)) {
                    return false;
                }
            }
            return map_array(c,
                v,
                88,
                true,
                0x1f22ae0,
                [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 16};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f16130(c, row, owner, operation_failure);
            });
        }
        bool entity_1f22f90(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 0, 16, false, 0x1f22f90, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 24, 16, 8, false, 0x1f22f90, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    40,
                    32,
                    12,
                    false,
                    0x1f22f90,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 0, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    56,
                    false,
                    0x1f22f90,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::int16_t read_1;
                if (!c.field<std::int16_t>(v, 48, read_1, operation_failure, 0x1f22f90)) {
                    return false;
                }
                operation_output = ExtentValue{static_cast<std::size_t>(static_cast<std::int64_t>(read_1)), 20};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 0, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    72,
                    64,
                    8,
                    false,
                    0x1f22f90,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 0, operation_failure);
            })) {
                return false;
            }

            return counted(c,
                v,
                88,
                80,
                8,
                false,
                0x1f22f90,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 0, operation_failure);
            });
        }
        /** @brief SP 1e50560 读取64B及四组数组，MP 1d35540的96B私有头另有两组。 */
        bool entity_1f236c0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            for (std::size_t offset = 0; offset < v.size; offset += 16) {
                if (!counted(c, v, offset, offset + 8, 4, false, 0x1f236c0, operation_failure, {})) {
                    return false;
                }
            }
            return true;
        }
        bool entity_1f23bd0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    16,
                    40,
                    false,
                    0x1f23bd0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f26380(c, row, owner, operation_failure);
            })) {
                return false;
            }

            return map_array(c,
                v,
                8,
                false,
                0x1f23bd0,
                [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 24};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return auxiliary::body_1e01ca0(c, row, operation_failure);
            });
        }
        bool entity_1ec6d40(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c,
                v,
                0,
                8,
                16,
                false,
                0x1ec6d40,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6c40_row(c, row, owner, operation_failure);
            });
        }
        bool entity_1ec6c40_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c,
                v,
                0,
                8,
                16,
                false,
                0x1ec6c40,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6a40_row(c, row, owner, operation_failure);
            });
        }
        bool entity_1ec6a40_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c, v, 0, 8, 4, false, 0x1ec6a40, operation_failure, {});
        }
        bool entity_1f44e90_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c, v, 0, 8, 4, false, 0x1f44e90, operation_failure, {});
        }
        bool entity_1f16130(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, 40, true, 0x1f16130, operation_failure, {});
        }
        bool entity_1f26380(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 16, 32, 8, false, 0x1f26380, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 24, 32, 2, false, 0x1f26380, operation_failure, {});
        }
        bool entity_1f46880(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!text(c, v, 0, 0x1f46880, operation_failure)) {
                return false;
            }

            return map_array(c,
                v,
                16,
                false,
                0x1f46880,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(owner, 0, read_1, operation_failure, 0x1f46880)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 1};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1f475b0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    16,
                    false,
                    0x1f475b0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 11, read_1, operation_failure, 0x1f475b0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 32};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    32,
                    false,
                    0x1f475b0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 24, read_1, operation_failure, 0x1f475b0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 32};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f46ce0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            return map_array(c,
                v,
                48,
                false,
                0x1f475b0,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 40, read_1, operation_failure, 0x1f475b0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 2};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1f46ce0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 4, 4, false, 0x1f46ce0, operation_failure, {})) {
                return false;
            }

            return map_array(c,
                v,
                24,
                false,
                0x1f46ce0,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 16, read_1, operation_failure, 0x1f46ce0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 2};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1ed2b30(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, 0, 38, 0x1ed2b30, operation_failure);
        }
        bool entity_1ee04b0(Context &c, View v, View owner, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 9, 0x1ee04b0, operation_failure)) {
                return false;
            }
            // 2376B根的1e0d3a0读完typed槽后，按mark条件读取+8指向的28B。
            return owner.size != 2376 || fixed(c, v, 8, 28, true, 0x1e0d3a0, operation_failure, {});
        }
        bool entity_1e803c0(Context &c, View v, View owner, diagnostics::Failure &operation_failure) {
            // 新版 MP 0x1cbeb50、0x207d4c0 的 112 字节行按顺序解析材质和贴花遮罩。
            return map_array(c,
                v,
                0,
                false,
                0x1e803c0,
                [&](Context &c, ExtentValue &extent, diagnostics::Failure &failure) {
                    std::uint32_t count;
                    if (!c.field<std::uint32_t>(v, 8, count, failure, 0x1e803c0)) {
                        return false;
                    }
                    const auto stride =
                        count && owner.size == 2424 && c.alternative(WireLayout::map_entity_decal112) ? 112u : 104u;
                    extent = {count, stride};
                    return true;
                },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                const auto material_slot = row.size == 112 ? 0u : 64u;
                if (!c.asset_pointer(row, material_slot, 10, 0x1e292d0, operation_failure)) {
                    return false;
                }

                return c.asset_pointer(row, material_slot + 8, 126, 0x1e80050, operation_failure);
            });
        }
        bool entity_1f46780_row(
            Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return map_array(c,
                v,
                8,
                false,
                0x1f46780,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(v, 0, read_1, operation_failure, 0x1f46780)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 4};
                return true;
            },
                operation_failure,
                {});
        }
        bool entity_1f47210(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    16,
                    false,
                    0x1f47210,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 8, read_1, operation_failure, 0x1f47210)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 56};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f475b0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    32,
                    false,
                    0x1f47210,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1f47210)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 2};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    48,
                    false,
                    0x1f47210,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 40, read_1, operation_failure, 0x1f47210)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 32};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f46880(c, row, owner, operation_failure);
            })) {
                return false;
            }

            return counted(c,
                v,
                56,
                64,
                16,
                false,
                0x1f47210,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ec6c40_row(c, row, owner, operation_failure);
            });
        }
        bool entity_1f70470_row(Context &c, View v, View owner, diagnostics::Failure &operation_failure) {
            // 当前 MP 0x1db25cd、0x214060d 直接传递 +8 的字节数。
            return map_array(c,
                v,
                16,
                false,
                0x1f70470,
                [&](Context &c, ExtentValue &extent, diagnostics::Failure &failure) {
                    std::uint32_t count;
                    if (!c.field<std::uint32_t>(v, 8, count, failure, 0x1f70470)) {
                        return false;
                    }
                    const auto stride =
                        count && owner.size == 2424 && c.alternative(WireLayout::map_entity_byte_payload) ? 1u : 2u;
                    extent = {count, stride};
                    return true;
                },
                operation_failure);
        }
        bool entity_1f70940(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 76, 1, false, 0x1f70940, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 8, 80, 1, false, 0x1f70940, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 16, 72, 1, false, 0x1f70940, operation_failure, {});
        }
        bool entity_1f70b10(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 44, 1, false, 0x1f70b10, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 8, 48, 1, false, 0x1f70b10, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 16, 52, 4, false, 0x1f70b10, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 24, 56, 1, false, 0x1f70b10, operation_failure, {});
        }
        bool entity_1eabf70(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 16, 0, 16, false, 0x1eabf70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 24, 4, 16, false, 0x1eabf70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 32, 8, 34, false, 0x1eabf70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 40, 12, 4, false, 0x1eabf70, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 48, 0, 4, false, 0x1eabf70, operation_failure, {});
        }
        bool entity_1e95280(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            return counted(c, v, 96, 88, 52, true, 0x1e95280, operation_failure, {});
        }
        bool entity_1ed3c70(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            for (const auto at : {0, 24, 32}) {
                if (!text(c, v, at, 0x1ed3c70, operation_failure)) {
                    return false;
                }
            }
            if (!counted(c, v, 56, 52, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 72, 64, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 88, 80, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    104,
                    false,
                    0x1ed3c70,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 104};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1e95280(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 120, 112, 64, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 136, 128, 12, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 144, 132, 2, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 248, 236, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 264, 256, 1, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    272,
                    240,
                    64,
                    false,
                    0x1ed3c70,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f70b10(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 384, 372, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 400, 392, 1, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    408,
                    376,
                    24,
                    false,
                    0x1ed3c70,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f70470_row(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 496, 484, 4, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 512, 504, 1, false, 0x1ed3c70, operation_failure, {})) {
                return false;
            }

            return counted(c,
                v,
                520,
                488,
                96,
                false,
                0x1ed3c70,
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f70940(c, row, owner, operation_failure);
            });
        }
        bool entity_1ed15a0(Context &c, View v, [[maybe_unused]] View owner, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 24, 16, 32, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    48,
                    40,
                    56,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1e6abf0_row(c, row, owner, operation_failure);
            })) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 56, 16, read_1, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1ed3010(c, read_1, owner, operation_failure)) {
                return false;
            }

            if (!counted(c, v, 80, 72, 1, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    96,
                    88,
                    8,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ed2b30(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 104, 8, 8, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    120,
                    116,
                    8,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 131, 0x1ecfe20, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    128,
                    false,
                    0x1ed15a0,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 24};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return auxiliary::body_1e01ca0(c, row, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    136,
                    false,
                    0x1ed15a0,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 24};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f441c0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    152,
                    144,
                    56,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                if (!c.asset_pointer(row, 0, 8, 0x1e47990, operation_failure)) {
                    return false;
                }

                if (!script(c, row, 40, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(row, 8, 6, 0x1e5a030, operation_failure)) {
                    return false;
                }

                return script(c, row, 44, operation_failure);
            })) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!c.subview(v, 160, 600, read_2, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1ecf870(c, read_2, owner, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    v,
                    768,
                    760,
                    8,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 0, operation_failure);
            })) {
                return false;
            }

            const std::size_t shift = v.size == 2424 ? 48 : 0;
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
            if (!c.subview(v, 776, 336 + shift, read_3, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1ed3290(c, read_3, owner, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
            if (!c.subview(v, 1216 + shift, 176, read_4, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1ed3560(c, read_4, owner, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
            if (!c.subview(v, 1112 + shift, 80, read_5, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1e51af0(c, read_5, owner, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
            if (!c.subview(v, 1192 + shift, 24, read_6, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1e51770(c, read_6, owner, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    v,
                    1400 + shift,
                    1392 + shift,
                    96,
                    true,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ee04b0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    1416 + shift,
                    1408 + shift,
                    16,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1e803c0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            // MP两个地图的+0x5c8在下一组552B记录前各有四条80B；SP +0x598的原读取为40B。
            if (!counted(
                    c, v, 1432 + shift, 1424 + shift, shift ? 80u : 40u, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 1448 + shift, 1440 + shift, 20, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 1464 + shift, 1456 + shift, 8, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 1480 + shift, 1472 + shift, 16, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    1496 + shift,
                    1488 + shift,
                    552,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ed3c70(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 1512 + shift, 1504 + shift, 4, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    1528 + shift,
                    1520 + shift,
                    32,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ed39c0_row(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    1544 + shift,
                    1536 + shift,
                    64,
                    false,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f6feb0(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 1560 + shift, 1552 + shift, 8, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    1576 + shift,
                    1568 + shift,
                    48,
                    true,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1f71e00(c, row, owner, operation_failure);
            })) {
                return false;
            }

            if (!map_array(c,
                    v,
                    1608 + shift,
                    false,
                    0x1ed15a0,
                    [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 24};
                return true;
            },
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return auxiliary::body_1e01ca0(c, row, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    1624 + shift,
                    1620 + shift,
                    8,
                    true,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 74, 0x1ef1f20, operation_failure);
            })) {
                return false;
            }

            if (!counted(c,
                    v,
                    1640 + shift,
                    1636 + shift,
                    8,
                    true,
                    0x1ed15a0,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 153, 0x1f71660, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 1648 + shift, 1632 + shift, 4, true, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!c.with_stream(14, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                // 当前 MP 0x877a466、0x877a984 逐行访问并上传 932 字节水动态记录。
                return map_array(c,
                    v,
                    1704 + shift,
                    true,
                    0x1ed15a0,
                    [&](Context &c, ExtentValue &extent, diagnostics::Failure &failure) {
                        std::uint32_t count;
                        if (!c.field<std::uint32_t>(v, 1632 + shift, count, failure, 0x1ed15a0)) {
                            return false;
                        }
                        const auto stride = count && shift && c.alternative(WireLayout::map_entity_water_rows932)
                            ? 932u : 928u;
                        extent = {count, stride};
                        return true;
                    },
                    operation_failure);
            }, operation_failure)) {
                return false;
            }

            if (!counted(c, v, 1712 + shift, 1632 + shift, 8, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 1720 + shift, 1672 + shift, 16, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!map_array(c,
                    v,
                    1728 + shift,
                    false,
                    0x1ed15a0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x690 + shift, read_1, operation_failure, 0x1ed15a0)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 0x68c + shift, read_2, operation_failure, 0x1ed15a0)) {
                    return false;
                }
                operation_output = ExtentValue{static_cast<std::uint32_t>(read_1 + read_2), 2};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            if (!counted(c, v, 1736 + shift, 1684 + shift, 2, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!c.with_stream(14, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, 1744 + shift, 1656 + shift, 24, true, 0x1ed15a0, operation_failure, {});
            }, operation_failure)) {
                return false;
            }

            if (!c.with_stream(14, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, 1752 + shift, 1568 + shift, 36, true, 0x1ed15a0, operation_failure, {});
            }, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_7;
            if (!c.subview(v, 1760 + shift, 552, read_7, operation_failure, 0x1ed15a0)) {
                return false;
            }
            if (!entity_1ed3c70(c, read_7, owner, operation_failure)) {
                return false;
            }

            if (!counted(c, v, 2312 + shift, 1692 + shift, 36, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!counted(c, v, 2320 + shift, 1632 + shift, 28, false, 0x1ed15a0, operation_failure, {})) {
                return false;
            }

            if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, 2328 + shift, 1696 + shift, 16, false, 0x1ed15a0, operation_failure, {});
            }, operation_failure)) {
                return false;
            }

            if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, v, 2336 + shift, 1700 + shift, 2, false, 0x1ed15a0, operation_failure, {});
            }, operation_failure)) {
                return false;
            }

            return map_array(c,
                v,
                2368 + shift,
                false,
                0x1ed15a0,
                [](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 56};
                return true;
            },
                operation_failure,
                [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return entity_1eabf70(c, row, owner, operation_failure);
            });
        }
        bool entity_map(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return entity_1ed15a0(c, v, v, operation_failure);
            }, operation_failure);
        }
        // AI spline's native hierarchy uses the same gated counted-array mechanism as
        // other map inputs. Counts and child fields are reached only on inline reads.
        bool spline_links16(
            Context &c, View v, std::size_t stride, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return counted(c, v, 0, 8, stride, true, rva, operation_failure, {});
        }
        bool spline_points40(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 32, 12, true, rva, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 8, 28, 8, true, rva, operation_failure, {});
        }
        bool spline_path48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script(c, v, 40, operation_failure)) {
                return false;
            }

            if (!map_array(c,
                    v,
                    16,
                    true,
                    0x1e2f4a0,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 14, read_1, operation_failure, 0x1e2f4a0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 6};
                return true;
            },
                    operation_failure,
                    {})) {
                return false;
            }

            return map_array(c,
                v,
                32,
                true,
                0x1e2f4a0,
                [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1e2f4a0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 4};
                return true;
            },
                operation_failure,
                {});
        }
        bool spline_group32(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 0, 8, 8, true, 0x1e31910, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 24, 16, 12, true, 0x1e31910, operation_failure, {});
        }
        bool spline_branch48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    24,
                    40,
                    true,
                    0x1e2d7c0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return spline_points40(c, row, 0x1e2d520, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 8, 24, 1, true, 0x1e2d7c0, operation_failure, {})) {
                return false;
            }

            if (!counted(c,
                    v,
                    16,
                    28,
                    16,
                    true,
                    0x1e2d7c0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return spline_links16(c, row, 4, 0x1e2bb80, operation_failure);
            })) {
                return false;
            }

            return counted(c, v, 32, 40, 4, true, 0x1e2d7c0, operation_failure, {});
        }
        bool spline_group48(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    36,
                    40,
                    true,
                    0x1e2b930,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return spline_points40(c, row, 0x1e2b5e0, operation_failure);
            })) {
                return false;
            }

            if (!counted(c, v, 8, 36, 1, true, 0x1e2b930, operation_failure, {})) {
                return false;
            }

            return counted(c,
                v,
                16,
                40,
                16,
                true,
                0x1e2b930,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return spline_links16(c, row, 4, 0x1e2bb80, operation_failure);
            });
        }
        bool ai_spline(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr auto reader = 0x1e3cfb0;
            const auto raw_rows =
                [&](Context &source, std::size_t slot, std::size_t count_at, diagnostics::Failure &issue) {
                if (!map_array(source,
                        v,
                        slot,
                        true,
                        reader,
                        [&](Context &source, ExtentValue &extent, diagnostics::Failure &issue) {
                    std::uint32_t count;
                    if (!source.field<std::uint32_t>(v, count_at, count, issue, reader)) {
                        return false;
                    }
                    const auto stride = count ? (source.alternative(WireLayout::ai_spline_raw16) ? 16u : 12u) : 0u;
                    extent = {count, stride};
                    return true;
                },
                        issue)) {
                    return false;
                }
                source.observe_field(
                    v, count_at, {.kind = ObservedField::Kind::unsigned_integer, .width = 4, .reader = reader});
                source.set_array_count_source(v, slot, count_at, 4, 4);
                return true;
            };
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (!counted(c, v, 8, 96, 48, true, 0x1e3cfb0, operation_failure, spline_path48)) {
                    return false;
                }

                if (!counted(c,
                        v,
                        16,
                        24,
                        16,
                        true,
                        0x1e3cfb0,
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return spline_links16(c, row, 8, 0x1e2f180, operation_failure);
                })) {
                    return false;
                }
                if (!counted(c, v, 32, 100, 32, true, 0x1e3cfb0, operation_failure, spline_group32)) {
                    return false;
                }

                if (!counted(c, v, 40, 104, 48, true, 0x1e3cfb0, operation_failure, spline_branch48)) {
                    return false;
                }

                if (!counted(c, v, 48, 108, 4, true, 0x1e3cfb0, operation_failure, {})) {
                    return false;
                }
                if (!counted(c, v, 64, 116, 20, true, 0x1e3cfb0, operation_failure, {})) {
                    return false;
                }
                if (!raw_rows(c, 56, 112, operation_failure)) {
                    return false;
                }
                if (!counted(c, v, 72, 120, 48, true, 0x1e3cfb0, operation_failure, spline_group48)) {
                    return false;
                }

                if (!counted(c, v, 80, 124, 4, true, 0x1e3cfb0, operation_failure, {})) {
                    return false;
                }
                return raw_rows(c, 88, 128, operation_failure);
            }, operation_failure);
        }
        bool object_data64(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto [at, count, stride] : {std::tuple{24, 0, 4},
                     std::tuple{32, 4, 8},
                     std::tuple{40, 8, 16},
                     std::tuple{48, 12, 12},
                     std::tuple{56, 16, 1}}) {
                if (!counted(c, v, at, count, stride, false, 0x1ed1020, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool object_script_row64(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    24,
                    40,
                    16,
                    false,
                    0x1f47dc0,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return script(c, row, 8, operation_failure);
            })) {
                return false;
            }

            if (!script(c, v, 44, operation_failure)) {
                return false;
            }

            if (!script(c, v, 48, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 56, 60, 0x1e2f840, operation_failure);
        }
        bool object_data96(Context &c, View v, diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 0, 64, read_1, operation_failure, 0x1ed5310)) {
                return false;
            }
            if (!object_data64(c, read_1, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View scripts;
            if (!c.subview(v, 64, 16, scripts, operation_failure, 0x1ed5310)) {
                return false;
            }
            if (!counted(c, scripts, 8, 0, 64, false, 0x1ee22d0, operation_failure, object_script_row64)) {
                return false;
            }

            return counted(c,
                v,
                88,
                80,
                8,
                true,
                0x1ed5310,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 0, 275, 0x1f14060, operation_failure);
            });
        }
        bool object_model_refs72(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    48,
                    24,
                    true,
                    0x1ed5470,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 16, 2, 0x1e8cf40, operation_failure);
            })) {
                return false;
            }

            for (const auto [at, count, stride] : {std::tuple{8, 52, 32},
                     std::tuple{16, 56, 20},
                     std::tuple{24, 60, 20},
                     std::tuple{32, 64, 12},
                     std::tuple{40, 48, 2}}) {
                if (!counted(c, v, at, count, stride, true, 0x1ed5470, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }
        bool map_game_objects(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                // Load_MapGameObjects (1ed4f80) and Load_MapEnts share these child
                // structures. Keep their current fields in one place, including the
                // 176-byte component's final reference at168 (the frozen form had168).
                if (!fixed(c, v, 16, 96, false, 0x1ed4f80, operation_failure, object_data96)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, 64, 72, read_1, operation_failure, 0x1ed4f80)) {
                    return false;
                }
                if (!object_model_refs72(c, read_1, operation_failure)) {
                    return false;
                }

                if (!auxiliary::variant_body(c,
                        v,
                        24,
                        336,
                        384,
                        WireLayout::map_entities_root2424,
                        0x1ed4f80,
                        [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return entity_1ed3290(c, row, v, operation_failure);
                },
                        operation_failure)) {
                    return false;
                }
                if (!fixed(c,
                        v,
                        56,
                        600,
                        false,
                        0x1ed4f80,
                        operation_failure,
                        [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return entity_1ecf870(c, row, v, operation_failure);
                })) {
                    return false;
                }
                if (!fixed(c,
                        v,
                        32,
                        176,
                        false,
                        0x1ed4f80,
                        operation_failure,
                        [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return entity_1ed3560(c, row, v, operation_failure);
                })) {
                    return false;
                }
                if (!fixed(c,
                        v,
                        40,
                        80,
                        false,
                        0x1ed4f80,
                        operation_failure,
                        [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return entity_1e51af0(c, row, v, operation_failure);
                })) {
                    return false;
                }
                return fixed(c,
                    v,
                    48,
                    24,
                    false,
                    0x1ed4f80,
                    operation_failure,
                    [&](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!entity_1e51770(c, row, v, operation_failure)) {
                        return false;
                    }

                    return true;
                });
            }, operation_failure);
        }
        bool collision_object(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!map_array(c,
                    v,
                    96,
                    true,
                    0x1f4d630,
                    [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 62, read_1, operation_failure, 0x1f4d630)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 16};
                return true;
            },
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, row, 8, 0, 16, false, 0x1f4d530, operation_failure, {});
            })) {
                return false;
            }
            if (!c.asset_pointer(v, 80, 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 88, 10, 0x1e292d0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 112, 161, 0x1f4d780, operation_failure) ||
                !c.asset_pointer(v, 120, 146, 0x1ecbad0, operation_failure)) {
                return false;
            }
            c.describe_field(v, 80, "material_0");
            c.describe_field(v, 88, "material_1");
            c.describe_field(v, 112, "time_lapse_sky");
            c.describe_field(v, 120, "light_state");
            return true;
        }
        bool collision_group(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 16, 8, 16, false, 0x1f88300, operation_failure, {})) {
                return false;
            }

            return counted(c, v, 24, 8, 4, false, 0x1f88300, operation_failure, {});
        }
        bool collision_shapes(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c, v, 8, 16, 120, true, 0x1e36360, operation_failure, {})) {
                return false;
            }

            return counted(c,
                v,
                24,
                32,
                40,
                true,
                0x1e36360,
                operation_failure,
                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return counted(c, row, 24, 32, 8, true, 0x1e36200, operation_failure, {});
            });
        }
        bool collision_entry(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 302, 0x1ec6040, operation_failure)) {
                return false;
            }

            return fixed(c, v, 8, 16, true, 0x1ec6740, operation_failure, {});
        }
        bool collision_entry_group(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, 16, false, 0x1ec64e0, operation_failure, collision_entry);
        }
        bool collision_map(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (diagnostics::Failure validation_failure;
                !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                constexpr auto rva = 0x1fa7ca0;
                if (!c.asset_pointer(v, 8, 37, 0x1ed1330, operation_failure)) {
                    return false;
                }

                if (!map_array(c,
                        v,
                        16,
                        false,
                        rva,
                        [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint16_t read_1;
                    if (!c.field<std::uint16_t>(v, 0x220c, read_1, operation_failure, rva)) {
                        return false;
                    }
                    std::uint8_t read_2;
                    if (!c.field<std::uint8_t>(v, 0x220f, read_2, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = ExtentValue{static_cast<std::size_t>(read_1) + read_2, 128};
                    return true;
                },
                        operation_failure,
                        collision_object)) {
                    return false;
                }
                c.describe_field(v, 16, "collision_objects", "u16(+0x220C) + u8(+0x220F)");

                if (!counted(c, v, 24, 0xe8, 1, false, rva, operation_failure, {})) {
                    return false;
                }

                if (!map_array(c,
                        v,
                        32,
                        false,
                        rva,
                        [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint8_t read_1;
                    if (!c.field<std::uint8_t>(v, 0x220e, read_1, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, 16};
                    return true;
                },
                        operation_failure,
                        {})) {
                    return false;
                }

                if (!fixed(c, v, 40, 0x2018, true, rva, operation_failure, {})) {
                    return false;
                }

                if (!fixed(c, v, 48, 40, true, rva, operation_failure, collision_shapes)) {
                    return false;
                }

                if (!counted(c, v, 112, 0x78, 32, false, rva, operation_failure, collision_group)) {
                    return false;
                }

                if (!text(c, v, 56, rva, operation_failure)) {
                    return false;
                }

                if (!text(c, v, 64, rva, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 72, 258, 0x1eb6de0, operation_failure)) {
                    return false;
                }

                if (!map_array(c,
                        v,
                        80,
                        false,
                        rva,
                        [&](Context &c, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint8_t read_1;
                    if (!c.field<std::uint8_t>(v, 0x2210, read_1, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, 8};
                    return true;
                },
                        operation_failure,
                        [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(row, 0, 146, 0x1ecbad0, operation_failure);
                })) {
                    return false;
                }

                c.describe_field(v, 72, "weather_map");
                c.describe_field(v, 80, "light_states", "u8(+0x2210)");
                c.set_array_count_source(v, 80, 0x2210, 1, 0);

                if (!c.asset_pointer(v, 96, 274, 0x1f2ca50, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 104, 402, 0x1f3ebb0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 0x2218, 367, 0x1e87f80, operation_failure)) {
                    return false;
                }

                return fixed(c,
                    v,
                    88,
                    0x4000,
                    true,
                    rva,
                    operation_failure,
                    [](Context &c, View data, diagnostics::Failure &operation_failure) -> bool {
                    for (std::size_t i = 0; i < 1024; ++i) {
                        if (!c.check(operation_failure)) {
                            return false;
                        }

                        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                        if (!c.subview(data, i * 16, 16, read_1, operation_failure, 0x1ec64e0)) {
                            return false;
                        }
                        if (!collision_entry_group(c, read_1, operation_failure)) {
                            return false;
                        }
                    }
                    return true;
                });
            }, validation_failure)) {
                operation_failure = validation_failure;
                return false;
            }

            return true;
        }
    } // namespace
    bool read_light_auxiliary(
        Context &ctx, View object, bool allow_expanded, std::uint32_t reader_rva, diagnostics::Failure &failure) {
        const auto auxiliary_extent = [allow_expanded](Context &source, ExtentValue &extent, diagnostics::Failure &) {
            const bool expanded = allow_expanded && source.alternative(WireLayout::light_auxiliary88);
            extent = {1, expanded ? 88u : 64u};
            return true;
        };
        return map_array(ctx, object, 0x18, false, reader_rva, auxiliary_extent, failure);
    }
    bool read_map_light_record(
        Context &ctx, View object, bool allow_expanded_auxiliary, diagnostics::Failure &failure) {
        // MP 01cdd7a1–01cdd83b：+0x18 借用 88 B，父灯记录为 280 B。
        return fixed(ctx, object, 0, 72, false, 0x1e31440, failure, no_children) &&
            ctx.asset_pointer(object, 8, 43, 0x1e2f6c0, failure) &&
            ctx.asset_pointer(object, 0x10, 309, 0x1e2e6e0, failure) &&
            read_light_auxiliary(ctx, object, allow_expanded_auxiliary, 0x1e31440, failure) &&
            ctx.asset_pointer(object, 0x20, 171, 0x1dfd150, failure) &&
            fixed(ctx, object, 0x108, 72, false, 0x1e31440, failure, collision_planes);
    }
    bool map_inputs_supports(std::uint32_t kind) {
        return kind == 243 || kind == 35 || kind == 37 || kind == 28 || kind == 29 || kind == 32 || kind == 33 ||
            kind == 34 || kind == 39 || kind == 118 || kind == 119 || kind == 149 || kind == map_circle_template_kind;
    }
    bool walk_map_inputs(Context &c, diagnostics::Failure &operation_failure) {
        std::size_t size = 0;
        bool (*body)(Context &, View, diagnostics::Failure &) = nullptr;
        switch (c.kind) {
        case 243: {
            size = 136;
            body = ai_spline;
            break;
        }
        case 35: {
            size = 144;
            body = map_game_objects;
            break;
        }
        case 37: {
            size = c.alternative(WireLayout::map_entities_root2424) ? 2424 : 2376;
            body = entity_map;
            break;
        }
        case 28: {
            size = 0x2220;
            body = collision_map;
            break;
        }
        case 29: {
            size = 16;
            body = body_1e06650;
            break;
        }
        case 32: {
            size = 176;
            body = body_1e8d070;
            break;
        }
        case 33: {
            size = 192;
            body = body_1e76680;
            break;
        }
        case 34: {
            size = 24;
            body = body_1ee1440;
            break;
        }
        case 39: {
            size = 24;
            break;
        }
        case 118: {
            size = c.alternative(WireLayout::vhm_data) ? 80 : 64;
            body = body_1ef2b60;
            break;
        }
        case 119: {
            size = 72;
            body = body_1ef5a90;
            break;
        }
        case 149: {
            size = 216;
            body = body_1dd21b0;
            break;
        }
        case map_circle_template_kind: {
            size = 72;
            body = map_circle_template;
            break;
        }
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (c.kind == 39) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(v, 8, 16, read_1, operation_failure, 0x1e66800)) {
                    return false;
                }
                return spawn_rows72(c, read_1, operation_failure);
            }, operation_failure);
        }
        return body(c, v, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
