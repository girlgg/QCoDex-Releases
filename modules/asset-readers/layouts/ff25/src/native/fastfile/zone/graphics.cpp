#include <qcodex/localization/message.hpp>
// Physical material bodies from vm.rs and shader bodies from registry/misc;
// retain their serialized buffers, typed fields and source bindings.
#include "zone.hpp"
#include "../../material_layout.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        template<class F>
        bool reference(Context &c,
            View parent,
            std::size_t slot,
            bool gate,
            std::uint32_t rva,
            F &&body,
            diagnostics::Failure &operation_failure) {
            c.observe_field(parent, slot, {.kind = ObservedField::Kind::reference, .width = 8, .reader = rva});
            std::uint64_t key;
            if (!c.field<std::uint64_t>(parent, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(parent, slot, rva, key, operation_failure)) {
                return false;
            }

            Reference ref;
            if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate)) {
                return false;
            }
            if (gate && !ref.inline_data) {
                return true;
            }
            if (!body(c, ref, operation_failure)) {
                return false;
            }

            return c.finish_reference(ref, operation_failure);
        }
        bool fixed(Context &c,
            View parent,
            std::size_t slot,
            std::size_t size,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &body = {}) {
            c.observe_field(parent,
                slot,
                {.kind = ObservedField::Kind::array, .width = 8, .count = 1, .stride = size, .reader = rva});
            return reference(c,
                parent,
                slot,
                gate,
                rva,
                [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::pair<View, bool> read_1;
                if (!ctx.read(size, read_1, operation_failure)) {
                    return false;
                }
                const auto [allocation, recurse] = read_1;
                View value;
                if (!ctx.bind_reference(ref, allocation, value, operation_failure)) {
                    return false;
                }
                if (recurse && body) {
                    if (!body(ctx, value, operation_failure)) {
                        return false;
                    }
                }

                return true;
            },
                operation_failure);
        }
        bool shader_node(Context &c, View v, diagnostics::Failure &operation_failure) {
            return reference(c,
                v,
                24,
                true,
                0x1e08e60,
                [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t count;
                if (!ctx.field<std::int32_t>(v, 32, count, operation_failure, 0x1e08e60)) {
                    return false;
                }
                if (count < 0) {
                    operation_failure = ctx.failure(0x1e08e60,
                        32,
                        "invalid_input",
                        qcodex::localization::message("message.graphics.negative_signed_shader_byte_count"));
                    return false;
                }
                ctx.observe_field(v,
                    24,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = static_cast<std::size_t>(count),
                        .stride = 1,
                        .reader = 0x1e08e60,
                        .count_offset = 32,
                        .count_width = 4,
                        .name = "bytecode"});
                ctx.describe_field(v, 32, "bytecode_length");
                std::pair<View, bool> read_1;
                if (!ctx.read(static_cast<std::size_t>(count), read_1, operation_failure)) {
                    return false;
                }
                const auto [data, _] = read_1;
                if (View validated_view; !ctx.bind_reference(ref, data, validated_view, operation_failure)) {
                    return false;
                }

                return true;
            },
                operation_failure);
        }
        bool shader_group(Context &c, View v, std::size_t slot, diagnostics::Failure &operation_failure) {
            return fixed(c,
                v,
                slot,
                24,
                true,
                0x1e094e0,
                operation_failure,
                [](Context &c, View group, diagnostics::Failure &operation_failure) -> bool {
                for (const auto at : {0, 8, 16}) {
                    if (!fixed(c, group, at, 72, true, 0x1e098b0, operation_failure, shader_node)) {
                        return false;
                    }
                }
                return true;
            });
        }
        bool library_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            return reference(c,
                v,
                16,
                true,
                0x1e5c8e0,
                [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(v, 24, read_1, operation_failure, 0x1e5c8e0)) {
                    return false;
                }
                ctx.observe_field(v,
                    16,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = read_1,
                        .stride = 1,
                        .reader = 0x1e5c8e0,
                        .count_offset = 24,
                        .count_width = 4,
                        .name = "bytecode"});
                ctx.describe_field(v, 24, "bytecode_length");
                std::pair<View, bool> read_2;
                if (!ctx.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [raw, _] = read_2;
                if (View validated_view; !ctx.bind_reference(ref, raw, validated_view, operation_failure)) {
                    return false;
                }
                return true;
            },
                operation_failure);
        }
        bool compute_shader(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!shader_group(c, v, 16, operation_failure)) {
                return false;
            }

            if (!shader_group(c, v, 24, operation_failure)) {
                return false;
            }
            c.describe_field(v, 16, "group_10");
            c.describe_field(v, 24, "group_18");
            const auto loaded = reference(c,
                v,
                32,
                true,
                0x1e092e0,
                [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!ctx.field<std::uint32_t>(v, 12, count, operation_failure, 0x1e092e0)) {
                    return false;
                }
                std::size_t read_1;
                if (!ctx.checked_size(count, 8, read_1, operation_failure, 0x1e092e0, 12)) {
                    return false;
                }
                ctx.observe_field(v,
                    32,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = count,
                        .stride = 8,
                        .reader = 0x1e092e0,
                        .count_offset = 12,
                        .count_width = 4});
                std::pair<View, bool> read_2;
                if (!ctx.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_2;
                View values;
                if (!ctx.bind_reference(ref, data, values, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t n = 0; n < count; ++n) {
                        if (!ctx.check(operation_failure)) {
                            return false;
                        }

                        if (!shader_group(ctx, values, n * 8, operation_failure)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
            if (loaded) {
                c.observe_field(
                    v, 12, {.kind = ObservedField::Kind::unsigned_integer, .width = 4, .name = "group_count"});
                c.describe_field(v, 32, "groups", "u32(+0x0c) for a local inline target");
            }
            return loaded;
        }
        bool shader_library(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!reference(c,
                    v,
                    16,
                    true,
                    0x1e5c5e0,
                    [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(v, 24, read_1, operation_failure, 0x1e5c5e0)) {
                    return false;
                }
                ctx.observe_field(v,
                    16,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = read_1,
                        .stride = 1,
                        .reader = 0x1e5c5e0,
                        .count_offset = 24,
                        .count_width = 4});
                std::pair<View, bool> read_2;
                if (!ctx.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [raw, _] = read_2;
                if (View validated_view; !ctx.bind_reference(ref, raw, validated_view, operation_failure)) {
                    return false;
                }
                return true;
            },
                    operation_failure)) {
                return false;
            }

            c.describe_field(v, 16, "bytecode", "u32(+0x18) for a local inline target");
            const auto loaded = reference(c,
                v,
                48,
                true,
                0x1e5c5e0,
                [&](Context &ctx, Reference &ref, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!ctx.field<std::uint32_t>(v, 56, count, operation_failure, 0x1e5c5e0)) {
                    return false;
                }
                std::size_t read_1;
                if (!ctx.checked_size(count, 8, read_1, operation_failure, 0x1e5c9e0)) {
                    return false;
                }
                ctx.observe_field(v,
                    48,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = count,
                        .stride = 8,
                        .reader = 0x1e5c9e0,
                        .count_offset = 56,
                        .count_width = 4});
                std::pair<View, bool> read_2;
                if (!ctx.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_2;
                View values;
                if (!ctx.bind_reference(ref, data, values, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    for (std::size_t n = 0; n < count; ++n) {
                        if (!ctx.check(operation_failure)) {
                            return false;
                        }

                        if (!fixed(ctx, values, n * 8, 56, true, 0x1e5c9e0, operation_failure, library_row)) {
                            return false;
                        }
                    }
                }

                return true;
            },
                operation_failure);
            if (loaded) {
                c.observe_field(
                    v, 24, {.kind = ObservedField::Kind::unsigned_integer, .width = 4, .name = "bytecode_length"});
                c.observe_field(
                    v, 56, {.kind = ObservedField::Kind::unsigned_integer, .width = 4, .name = "candidate_count"});
                c.describe_field(v, 48, "candidates", "u32(+0x38) for a local inline target");
            }
            return loaded;
        }
        bool material(Context &c, View v, MaterialLayout layout, diagnostics::Failure &operation_failure) {
            std::uint64_t discriminator;
            if (!c.field<std::uint64_t>(v, layout.offset(0x18), discriminator, operation_failure, 0x1e6b4d0)) {
                return false;
            }
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, layout.offset(0x68), read_1, operation_failure, 0x1e6b4d0)) {
                return false;
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, layout.offset(0x69), read_2, operation_failure, 0x1e6b4d0)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            std::uint8_t read_3;
            if (!c.field<std::uint8_t>(v, layout.offset(0x6d), read_3, operation_failure, 0x1e6b4d0)) {
                return false;
            }
            std::uint8_t read_4;
            if (!c.field<std::uint8_t>(v, layout.offset(0x6e), read_4, operation_failure, 0x1e6b4d0)) {
                return false;
            }
            const auto count = read_3, d = read_4;
            if (!c.asset_pointer(v,
                    layout.offset(0x20),
                    discriminator == 0x1000000 ? 125 : 13,
                    discriminator == 0x1000000 ? 0x1e2ba70 : 0x1e6d300,
                    operation_failure)) {
                return false;
            }

            if (std::optional<View> validated_view;
                !array(c, v, layout.offset(0x28), a, 2, true, 0x1e6b4d0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view; !array(c,
                    v,
                    layout.offset(0x30),
                    count,
                    8,
                    true,
                    0x1e6b4d0,
                    validated_view,
                    operation_failure,
                    [](Context &c, View slot, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(slot, 0, 14, 0x1dc1680, operation_failure);
            })) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, layout.offset(0x38), b, 2, true, 0x1e6b4d0, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, layout.offset(0x40), d, 16, true, 0x1e6b4d0, validated_view, operation_failure)) {
                return false;
            }
            if (!c.with_stream(3, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                std::optional<View> operation_checked;
                return array(ctx, v, layout.offset(0x48), 1, 32, true, 0x1e6b4d0, operation_checked, operation_failure);
            }, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, layout.offset(0x50), 171, 0x1dfd150, operation_failure);
        }
        bool movie_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool alternate = v.size == 48;
            std::optional<View> operation_checked;
            if (!reference_array(c,
                    v,
                    alternate ? 32 : 8,
                    1,
                    alternate ? 16 : 24,
                    false,
                    0x1e66bb0,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(row, 8, read_1, operation_failure, 0x1e666e0)) {
                    return false;
                }
                std::optional<View> operation_checked;
                return reference_array(
                    c, row, 0, read_1, 8, false, 0x1e666e0, {}, false, operation_checked, operation_failure);
            },
                    false,
                    operation_checked,
                    operation_failure)) {
                return false;
            }

            return string_field(c, v, alternate ? 40 : 16, 0x1e66bb0, operation_failure);
        }
        bool movie(Context &c, View v, diagnostics::Failure &operation_failure) {
            const bool alternate = v.size == 224;
            const std::size_t shift = alternate ? 48 : 0;
            if (!string_field(c, v, 8, 0x1ee5a50, operation_failure)) {
                return false;
            }

            for (const auto slot : {0x10, alternate ? 0x40 : 0x28}) {
                View read_1;
                if (!c.subview(v, slot, alternate ? 48 : 24, read_1, operation_failure, 0x1ee5a50)) {
                    return false;
                }
                if (!movie_descriptor(c, read_1, operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(v, 0x58 + shift, 14, 0x1e29540, operation_failure)) {
                return false;
            }

            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(v, 0x98 + shift, read_2, operation_failure, 0x1ee5a50)) {
                return false;
            }
            if (std::optional<View> validated_view; !reference_array(c,
                    v,
                    0x90 + shift,
                    read_2,
                    16,
                    false,
                    0x1ee5a50,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(row, 8, 171, 0x1e67360, operation_failure);
            },
                    false,
                    validated_view,
                    operation_failure)) {
                return false;
            }
            std::uint32_t read_3;
            if (!c.field<std::uint32_t>(v, 0xa8 + shift, read_3, operation_failure, 0x1ee5a50)) {
                return false;
            }
            if (std::optional<View> validated_view; !reference_array(c,
                    v,
                    0xa0 + shift,
                    read_3,
                    24,
                    false,
                    0x1ee5a50,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t read_1;
                if (!c.field<std::uint8_t>(row, 12, read_1, operation_failure, 0x1e67080)) {
                    return false;
                }
                if (read_1 == 1) {
                    if (!string_field(c, row, 16, 0x1e67080, operation_failure)) {
                        return false;
                    }
                }

                return true;
            },
                    false,
                    validated_view,
                    operation_failure)) {
                return false;
            }

            return true;
        }
    } // namespace
    bool graphics_supports(std::uint32_t kind) {
        return kind == 10 || kind == 11 || kind == 12 || kind == 46 || kind == 125 || kind == 126 || kind == 171 ||
            kind == 193;
    }
    bool walk_graphics(Context &ctx, diagnostics::Failure &operation_failure) {
        const auto kind = ctx.kind;
        const auto material_root =
            kind == 10 && ctx.alternative(WireLayout::material_root112) ? material_root112 : material_root120;
        std::pair<View, bool> read_1;
        if (!ctx.read(kind == 10                         ? material_root.root_size
                    : kind == 11                         ? 40
                    : kind == 12                         ? 64
                    : kind == 46                         ? 448
                    : kind == 125                        ? 128
                    : kind == 126                        ? 24
                    : kind == 193                        ? 536
                    : ctx.alternative(WireLayout::movie) ? 224
                                                         : 176,
                read_1,
                operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 10: {
                if (!material(c, header, material_root, operation_failure)) {
                    return false;
                }

                break;
            }
            case 11: {
                if (!compute_shader(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 12: {
                if (!shader_library(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 46: {
                // MP 1C92800 / SP 1DD7D30 各自证实根+8是唯一图像槽。
                if (!c.asset_pointer(header, 8, 14, 0x1c929bf, operation_failure)) {
                    return false;
                }
                break;
            }
            case 125: {
                for (std::size_t slot = 8; slot <= 0x30; slot += 8) {
                    if (!c.asset_pointer(header, slot, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 126: {
                if (!c.asset_pointer(header, 8, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                break;
            }
            case 171: {
                if (!movie(c, header, operation_failure)) {
                    return false;
                }

                break;
            }
            case 193: {
                constexpr auto reader = 0x1edb880;
                c.observe_field(header,
                    528,
                    {.kind = ObservedField::Kind::reference,
                        .width = 8,
                        .reader = reader,
                        .alignment = 8,
                        .name = "auxiliary_table"});
                std::uint64_t key;
                if (!c.field<std::uint64_t>(header, 528, key, operation_failure, reader)) {
                    return false;
                }
                if (!key) {
                    break;
                }
                if (!c.reference_slot(header, 528, reader, key, operation_failure)) {
                    return false;
                }

                Reference ref;
                if (!c.begin_reference(key, 1, true, ref, operation_failure, true, ReferenceEffects::value)) {
                    return false;
                }
                if (ref.inline_data) {
                    // The root stays 536 bytes; only its raw table grows. Cached
                    // references do not select a wire shape they never serialize.
                    const auto size = c.alternative(WireLayout::material_sfx_table) ? 224u : 216u;
                    std::pair<View, bool> read_2;
                    if (!c.read(size, read_2, operation_failure, reader, 528)) {
                        return false;
                    }
                    c.observe_field(header,
                        528,
                        {.kind = ObservedField::Kind::array,
                            .width = 8,
                            .count = 1,
                            .stride = size,
                            .reader = reader,
                            .alignment = 8,
                            .name = "auxiliary_table",
                            .branch = "Inline source range"});
                    const auto [table, _] = read_2;
                    if (View validated_view; !c.bind_reference(ref, table, validated_view, operation_failure)) {
                        return false;
                    }
                    if (!c.finish_reference(ref, operation_failure)) {
                        return false;
                    }
                } else {
                    c.describe_field(
                        header, 528, {}, {}, ref.materialized ? "Existing source definition" : "No local source");
                }
                break;
            }
            default: {
                operation_failure = c.failure(0,
                    0,
                    "initialization_defect",
                    qcodex::localization::message("message.graphics.unknown_graphics_physical_reader"));
                return false;
            }
            }

            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
