#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "tables.hpp"
#include <array>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        // Frozen original dispatcher has no physical loader for these registry kinds.
        // Top-level-only rejections (including nested kind137) remain separate below.
        bool original_unimplemented(std::uint32_t kind) {
            constexpr std::uint32_t kinds[] = {132, 188, 249, 394};
            return std::ranges::find(kinds, kind) != std::end(kinds);
        }
        struct RawArray {
            std::size_t slot, count_at, stride;
            bool signed_count = false, gated = false;
        };
        struct RawReader {
            std::uint32_t kind, rva;
            std::size_t size;
            std::vector<RawArray> arrays;
            std::uint32_t stream = 15;
        };
        const RawReader raw_readers[] = {
            {15, 0x1ec3830, 24, {{16, 8, 16}}},
            {16, 0x1ec2570, 16, {{8, 0, 16}}},
            {17, 0x1ec1560, 24, {{0, 16, 16}, {8, 20, 16}}},
            {18, 0x1ec41f0, 16, {{0, 8, 72}}},
            {19, 0x1ec1110, 16, {{0, 8, 32}}},
            {23, 0x1ec2120, 16, {{0, 8, 24}}},
            {43, 0x1e2f920, 40, {{24, 20, 1}}},
            {64, 0x1e4c070, 24, {{16, 8, 1}}, 10},
            // MP 1CAC370 / SP 1DF1260：根 +0x10 使用 +0x08 的 u32 字节数。
            {65, 0x1cac370, 24, {{16, 8, 1}}},
            {99, 0x1f108f0, 32, {{8, 0x10, 12, true}}},
            {123, 0x1ecc720, 32, {{8, 24, 8, false, true}}},
            {165, 0x1e74c70, 24, {{0x10, 0xc, 32}}},
            {191, 0x1e9b090, 32, {{0x10, 0x18, 16}}},
            {198, 0x1d776b0, 24, {{8, 16, 16}}},
            {217, 0x1e8e160, 24, {{16, 8, 1}}},
            {235, 0x1ec0390, 24, {{8, 0x10, 32}}},
            {260, 0x1eca580, 24, {{8, 0x10, 8}}},
            {264, 0x1ec86a0, 24, {{8, 0x10, 56}}},
            // MP 与 SP 各自当前读取器确认 56B 根和三组 aux0 字节数组。
            {291, 0x1e7ebf8, 56, {{0x18, 0x08, 16}, {0x20, 0x0c, 16}, {0x28, 0x10, 8}}},
            {315, 0x1e91620, 24, {{16, 8, 1}}},
            {316, 0x1e8f880, 24, {{16, 8, 1}}},
            {317, 0x1e91a70, 24, {{16, 8, 1}}},
            {321, 0x1dd0200, 72, {{8, 0x10, 24}, {0x18, 0x20, 24}, {0x28, 0x30, 12}, {0x38, 0x40, 32}}},
            {354, 0x1ebe970, 24, {{8, 0x10, 16}}},
            {362, 0x1eef7e0, 184, {{0x50, 0x64, 12, false, true}}},
            {365, 0x1ee57f0, 24, {{16, 8, 20, true, true}}},
            {406, 0x1ddf5b0, 24, {{16, 8, 48}}},
        };
        bool delayed_signed(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            std::uint32_t rva,
            std::uint32_t rows_rva,
            const Child &child,
            diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, at, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, at, rva, key, operation_failure)) {
                return false;
            }

            Reference ref;
            if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                return false;
            }
            std::int32_t n;
            if (!c.field<std::int32_t>(v, count_at, n, operation_failure, rva)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(rva,
                    count_at,
                    "invalid_input",
                    qcodex::localization::message("message.particles.negative_signed_array_count"));
                return false;
            }
            std::size_t read_1;
            if (!c.checked_size(n, stride, read_1, operation_failure, rows_rva, count_at)) {
                return false;
            }
            std::pair<View, bool> read_2;
            if (!c.read(read_1, read_2, operation_failure)) {
                return false;
            }
            const auto [allocation, recurse] = read_2;
            View object;
            if (!c.bind_reference(ref, allocation, object, operation_failure)) {
                return false;
            }
            if (recurse) {
                for (std::size_t i = 0; i < static_cast<std::size_t>(n); ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    View read_3;
                    if (!c.subview(object, i * stride, stride, read_3, operation_failure, rows_rva)) {
                        return false;
                    }
                    if (!child(c, read_3, operation_failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
    } // namespace
    namespace {
        template<class Count>
        bool reference_array_impl(Context &ctx,
            View parent,
            std::size_t at,
            const Count &read_count,
            std::size_t stride,
            bool gated,
            std::uint32_t rva,
            const Child &child,
            bool size_before_reference,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!ctx.field<std::uint64_t>(parent, at, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                operation_output = std::optional<View>{};
                return true;
            }
            std::size_t count = 0, size = 0;
            if (size_before_reference) {
                std::size_t read_1;
                if (!read_count(read_1, operation_failure)) {
                    return false;
                }

                count = read_1;
                std::size_t read_2;
                if (!ctx.checked_size(count, stride, read_2, operation_failure, rva, at)) {
                    return false;
                }
                size = read_2;
            }
            if (!ctx.reference_slot(parent, at, rva, key, operation_failure)) {
                return false;
            }

            Reference ref;
            if (!ctx.begin_reference(key,
                    1,
                    gated,
                    ref,
                    operation_failure,
                    gated,
                    child ? ReferenceEffects::nested : ReferenceEffects::value)) {
                return false;
            }
            if (gated && !ref.inline_data) {
                operation_output = ref.materialized;
                return true;
            }
            if (!size_before_reference) {
                std::size_t read_3;
                if (!read_count(read_3, operation_failure)) {
                    return false;
                }

                count = read_3;
                std::size_t read_4;
                if (!ctx.checked_size(count, stride, read_4, operation_failure, rva, at)) {
                    return false;
                }
                size = read_4;
            }
            ctx.observe_field(parent,
                at,
                {.kind = ObservedField::Kind::array,
                    .width = 8,
                    .count = count,
                    .stride = stride,
                    .reader = rva,
                    .branch = ref.inline_data ? "Inline source range" : "Reference with resolved source extent"});
            std::pair<View, bool> read_5;
            if (!ctx.read(size, read_5, operation_failure, rva, at)) {
                return false;
            }
            const auto [allocation, recurse] = read_5;
            View object;
            if (!ctx.bind_reference(ref, allocation, object, operation_failure)) {
                return false;
            }
            const auto target = ref.materialized;
            if (recurse && child) {
                for (std::size_t n = 0; n < count; ++n) {
                    if (!ctx.check(operation_failure)) {
                        return false;
                    }

                    View read_6;
                    if (!ctx.subview(object, n * stride, stride, read_6, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(ctx, read_6, operation_failure)) {
                        return false;
                    }
                }
            }
            if (!ctx.finish_reference(ref, operation_failure)) {
                return false;
            }

            operation_output = std::move(target);
            return true;
        }
    } // namespace
    bool reference_array(Context &ctx,
        View parent,
        std::size_t at,
        std::size_t count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        const Child &child,
        bool size_before_reference,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::optional<View> read_1;
        if (!reference_array_impl(ctx,
                parent,
                at,
                [count](std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
            operation_output = count;
            return true;
        },
                stride,
                gated,
                rva,
                child,
                size_before_reference,
                read_1,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool reference_array(Context &ctx,
        View parent,
        std::size_t at,
        const std::function<bool(std::size_t &, diagnostics::Failure &)> &read_count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        const Child &child,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::optional<View> read_1;
        if (!reference_array_impl(
                ctx, parent, at, read_count, stride, gated, rva, child, false, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    std::optional<std::uint32_t> type_kind(std::uint32_t hash) {
        static constexpr auto indexed = [] {
            auto values = std::to_array(native_types);
            std::ranges::sort(values, {}, &NativeType::hash);
            return values;
        }();
        const auto found = std::ranges::lower_bound(indexed, hash, {}, &NativeType::hash);
        return found == indexed.end() || found->hash != hash ? std::optional<std::uint32_t>{} : found->kind;
    }
    std::optional<std::uint32_t> indexed_type_kind(std::uint16_t index) {
        const auto found = std::ranges::find(native_types, index, &NativeType::kind);
        return found == std::end(native_types) ? std::nullopt : std::optional<std::uint32_t>{found->kind};
    }
    bool supports(std::uint32_t kind) {
        if (kind == 9 || kind == 31 || kind == 117 || world_inputs_supports(kind) || world_water_supports(kind) ||
            variant_inputs_supports(kind) || map_inputs_supports(kind) || environment_inputs_supports(kind) ||
            vm_world_supports(kind) || legacy_inputs_supports(kind) || ai_inputs_supports(kind) ||
            final_prefix_supports(kind) || vehicle_inputs_supports(kind) || world_prerequisites_supports(kind) ||
            character_inputs_supports(kind) || simple_inputs_supports(kind) || feature_settings_supports(kind) ||
            provider_tail_supports(kind) || registry_structures_supports(kind) || material_inputs_supports(kind)) {
            return true;
        }
        return animation_inputs_supports(kind) || misc_inputs_supports(kind) || auxiliary_supports(kind) ||
            graphics_supports(kind) || structured_supports(kind) || models_supports(kind) || bones_supports(kind) ||
            effect_inputs_supports(kind) || weapons_supports(kind) || kind == 0 || kind == 1 || kind == 2 ||
            kind == 4 || kind == 5 || kind == 58 || kind == 73 || kind == 74 || kind == 124 || kind == 145 || kind == 208 ||
            kind == 236 || kind == 305 || kind == 7 || kind == 13 || kind == 14 || kind == 44 || kind == 45 ||
            kind == 53 || kind == 55 || kind == 63 || kind == 70 || kind == 76 || kind == 115 || kind == 116 ||
            kind == 186 || kind == 239 || std::ranges::find(leaves, kind, &LeafLayout::kind) != std::end(leaves) ||
            std::ranges::find(raw_readers, kind, &RawReader::kind) != std::end(raw_readers);
    }
    bool rejects_top_level(std::uint32_t kind) {
        return kind == 132 || kind == 137 || kind == 188 || kind == 249 || kind == 394 || kind == 413;
    }
    bool supports_observation(std::uint32_t kind) {
        return !rejects_top_level(kind) && !original_unimplemented(kind) && supports(kind);
    }
    bool array(Context &ctx,
        View parent,
        std::size_t at,
        std::size_t count,
        std::size_t stride,
        bool gated,
        std::uint32_t rva,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        const Child &child) {
        ctx.observe_model_field(parent, at, {iw_fastfile::ModelFieldRead::Kind::array, 8, count, stride});
        ctx.observe_field(parent,
            at,
            {.kind = ObservedField::Kind::array, .width = 8, .count = count, .stride = stride, .reader = rva});
        std::optional<View> read_1;
        if (!reference_array(ctx, parent, at, count, stride, gated, rva, child, true, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool string_field(
        Context &ctx, View parent, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
        ctx.observe_field(parent, at, {.kind = ObservedField::Kind::cstring, .width = 8, .reader = rva});
        std::uint64_t key;
        if (!ctx.field<std::uint64_t>(parent, at, key, operation_failure, rva)) {
            return false;
        }
        if (!key) {
            return true;
        }
        if (!ctx.reference_slot(parent, at, rva, key, operation_failure)) {
            return false;
        }

        Reference ref;
        if (!ctx.begin_reference(key, 1, true, ref, operation_failure, true, ReferenceEffects::value)) {
            return false;
        }
        if (ref.inline_data) {
            View text;
            if (!ctx.cstring(text, operation_failure)) {
                return false;
            }
            if (View validated_view; !ctx.bind_reference(ref, text, validated_view, operation_failure)) {
                return false;
            }
            if (!ctx.finish_reference(ref, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool read_buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
        if (c.buffer_descriptors.empty()) {
            operation_failure = c.failure(0x1e07020,
                0,
                "initialization_defect",
                qcodex::localization::message("message.readers.buffer_descriptor_stack_is_empty"));
            return false;
        }
        const auto descriptor = c.buffer_descriptors.back();
        std::uint32_t count;
        if (!c.field<std::uint32_t>(v, 8, count, operation_failure, 0x1e07020)) {
            return false;
        }
        std::int32_t flags;
        if (!c.field<std::int32_t>(v, 12, flags, operation_failure, 0x1e07020)) {
            return false;
        }
        const auto body = [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            std::optional<View> operation_checked;
            return array(ctx, v, 0, flags < 0 ? count : 0, 1, true, 0x1e07020, operation_checked, operation_failure);
        };
        if (descriptor.stream < 16) {
            return c.with_stream(static_cast<std::uint32_t>(descriptor.stream), body, operation_failure);
        }
        return body(c, operation_failure);
    }
    namespace {
        bool technique(Context &c, View v, bool alternate, diagnostics::Failure &operation_failure) {
            for (std::size_t at = 0x38; at <= 0x58; at += 8) {
                std::optional<View> validation;
                if (!array(c,
                        v,
                        at,
                        1,
                        alternate ? 104 : 112,
                        true,
                        0x1edcc20,
                        validation,
                        operation_failure,
                        [](Context &c, View shader, diagnostics::Failure &operation_failure) -> bool {
                    View read_1;
                    if (!c.subview(shader, 0x18, 16, read_1, operation_failure, 0x1edcc20)) {
                        return false;
                    }
                    return read_buffer(c, read_1, operation_failure);
                })) {
                    return false;
                }
                c.describe_field(v, at, {}, {}, alternate ? "104-byte shader record" : "112-byte shader record");
            }
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 0xa0, read_1, operation_failure, 0x1e6cc00)) {
                return false;
            }
            std::uint8_t read_2;
            if (!c.field<std::uint8_t>(v, 0x9e, read_2, operation_failure, 0x1e6cc00)) {
                return false;
            }
            const auto count = read_1, other = read_2;
            if (std::optional<View> validated_view;
                !array(c, v, 8, count, 16, false, 0x1e6cc00, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 0x60, count, 8, true, 0x1e6cc00, validated_view, operation_failure)) {
                return false;
            }
            if (std::optional<View> validated_view;
                !array(c, v, 0x80, other, 8, true, 0x1e6cc00, validated_view, operation_failure)) {
                return false;
            }

            c.describe_field(v, 8, {}, "u8(+0xa0)");
            c.describe_field(v, 0x60, {}, "u8(+0xa0)");
            c.describe_field(v, 0x80, {}, "u8(+0x9e)");
            return true;
        }
    } // namespace
    bool walk_reader(Context &ctx, diagnostics::Failure &operation_failure) {
        if (original_unimplemented(ctx.kind)) {
            operation_failure = ctx.failure(0x1f221d0,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.readers.original_asset_pointer_loader_is_not_translated"));
            return false;
        }
        if (ctx.kind == 117) {
            return walk_terrain(ctx, operation_failure);
        }
        if (world_inputs_supports(ctx.kind)) {
            return walk_world_inputs(ctx, operation_failure);
        }
        if (world_water_supports(ctx.kind)) {
            return walk_world_water(ctx, operation_failure);
        }
        if (variant_inputs_supports(ctx.kind)) {
            return walk_variant_inputs(ctx, operation_failure);
        }
        if (map_inputs_supports(ctx.kind)) {
            return walk_map_inputs(ctx, operation_failure);
        }
        if (vm_world_supports(ctx.kind)) {
            return walk_vm_world(ctx, operation_failure);
        }
        if (environment_inputs_supports(ctx.kind)) {
            return walk_environment_inputs(ctx, operation_failure);
        }
        if (ctx.kind == 31) {
            return walk_glass(ctx, operation_failure);
        }
        if (legacy_inputs_supports(ctx.kind)) {
            return walk_legacy_inputs(ctx, operation_failure);
        }
        if (ai_inputs_supports(ctx.kind)) {
            return walk_ai_inputs(ctx, operation_failure);
        }
        if (ctx.kind == 9) {
            return walk_mayhem(ctx, operation_failure);
        }
        if (final_prefix_supports(ctx.kind)) {
            return walk_final_prefix(ctx, operation_failure);
        }
        if (vehicle_inputs_supports(ctx.kind)) {
            return walk_vehicle_inputs(ctx, operation_failure);
        }
        if (world_prerequisites_supports(ctx.kind)) {
            return walk_world_prerequisites(ctx, operation_failure);
        }
        if (character_inputs_supports(ctx.kind)) {
            return walk_character_inputs(ctx, operation_failure);
        }
        if (simple_inputs_supports(ctx.kind)) {
            return walk_simple_inputs(ctx, operation_failure);
        }
        if (feature_settings_supports(ctx.kind)) {
            return walk_feature_settings(ctx, operation_failure);
        }
        if (provider_tail_supports(ctx.kind)) {
            return walk_provider_tail(ctx, operation_failure);
        }
        if (registry_structures_supports(ctx.kind)) {
            return walk_registry_structures(ctx, operation_failure);
        }
        if (material_inputs_supports(ctx.kind)) {
            return walk_material_inputs(ctx, operation_failure);
        }
        if (animation_inputs_supports(ctx.kind)) {
            return walk_animation_inputs(ctx, operation_failure);
        }
        if (misc_inputs_supports(ctx.kind)) {
            return walk_misc_inputs(ctx, operation_failure);
        }
        if (auxiliary_supports(ctx.kind)) {
            return walk_auxiliary(ctx, operation_failure);
        }
        if (graphics_supports(ctx.kind)) {
            return walk_graphics(ctx, operation_failure);
        }
        if (ctx.kind == 7) {
            return walk_surfaces(ctx, operation_failure);
        }
        if (ctx.kind == 58) {
            return walk_particles(ctx, operation_failure);
        }
        if (ctx.kind == 2) {
            return walk_physics_asset(ctx, operation_failure);
        }
        if (ctx.kind == 5) {
            return walk_physics_debug_data(ctx, operation_failure);
        }
        if (ctx.kind == 73) {
            return walk_scriptable(ctx, operation_failure);
        }
        if (ctx.kind == 74) {
            return walk_vector_field(ctx, operation_failure);
        }
        if (models_supports(ctx.kind)) {
            return walk_model(ctx, operation_failure);
        }
        if (bones_supports(ctx.kind)) {
            return walk_bones(ctx, operation_failure);
        }
        if (effect_inputs_supports(ctx.kind)) {
            return walk_effect_inputs(ctx, operation_failure);
        }
        if (weapons_supports(ctx.kind)) {
            return walk_weapons(ctx, operation_failure);
        }
        if (ctx.kind == 76) {
            return walk_streaming_info(ctx, operation_failure);
        }
        if (structured_supports(ctx.kind)) {
            return walk_structured(ctx, operation_failure);
        }
        if (ctx.kind == 0 || ctx.kind == 1 || ctx.kind == 4 || ctx.kind == 124 || ctx.kind == 145 || ctx.kind == 208 ||
            ctx.kind == 236 || ctx.kind == 305) {
            const auto kind = ctx.kind;
            std::size_t size = 24;
            switch (kind) {
            case 0: {
            }
            case 1: {
                size = 16;
                break;
            }
            case 4: {
                size = 88;
                break;
            }
            case 145: {
                size = 192;
                break;
            }
            case 208: {
                size = 184;
                break;
            }
            case 236: {
                size = 232;
                break;
            }
            }
            std::pair<View, bool> read_1;
            if (!ctx.read(size, read_1, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_1;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (kind == 0) {
                    std::optional<View> operation_checked;
                    if (!array(c,
                            header,
                            8,
                            1,
                            16,
                            false,
                            0x1e92400,
                            operation_checked,
                            operation_failure,
                            [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                        std::optional<View> primary_array_view;
                        if (!array(c,
                                v,
                                0,
                                1,
                                24,
                                false,
                                0x1e925d0,
                                primary_array_view,
                                operation_failure,
                                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            std::int32_t n;
                            if (!c.field<std::int32_t>(row, 8, n, operation_failure, 0x1e92000)) {
                                return false;
                            }
                            if (n < 0) {
                                operation_failure = c.failure(0x1e92000,
                                    8,
                                    "invalid_input",
                                    qcodex::localization::message(
                                        "message.legacy-inputs.negative_serialized_array_count"));
                                return false;
                            }
                            if (std::optional<View> validated_view; !array(c,
                                    row,
                                    16,
                                    n,
                                    72,
                                    false,
                                    0x1e92000,
                                    validated_view,
                                    operation_failure,
                                    [](Context &c, View entry, diagnostics::Failure &operation_failure) -> bool {
                                return c.asset_pointer(entry, 0, 193, 0x1ddf750, operation_failure);
                            })) {
                                return false;
                            }
                            return true;
                        })) {
                            return false;
                        }

                        std::optional<View> secondary_array_view;
                        if (!array(c,
                                v,
                                8,
                                1,
                                16,
                                false,
                                0x1e925d0,
                                secondary_array_view,
                                operation_failure,
                                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            std::int32_t n;
                            if (!c.field<std::int32_t>(row, 0, n, operation_failure, 0x1e91d00)) {
                                return false;
                            }
                            if (n < 0) {
                                operation_failure = c.failure(0x1e91d00,
                                    0,
                                    "invalid_input",
                                    qcodex::localization::message(
                                        "message.legacy-inputs.negative_serialized_array_count"));
                                return false;
                            }
                            if (std::optional<View> validated_view;
                                !array(c, row, 8, n, 40, false, 0x1e91d00, validated_view, operation_failure)) {
                                return false;
                            }
                            return true;
                        })) {
                            return false;
                        }

                        return true;
                    })) {
                        return false;
                    }

                } else if (kind == 1) {
                    std::optional<View> operation_checked;
                    if (!array(c,
                            header,
                            8,
                            1,
                            16,
                            false,
                            0x1e93180,
                            operation_checked,
                            operation_failure,
                            [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                        if (std::optional<View> validated_view; !array(c,
                                v,
                                0,
                                1,
                                24,
                                false,
                                0x1e93350,
                                validated_view,
                                operation_failure,
                                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            return delayed_signed(c,
                                row,
                                16,
                                8,
                                32,
                                0x1e92d80,
                                0x1e92d80,
                                [](Context &c, View entry, diagnostics::Failure &operation_failure) -> bool {
                                if (!c.asset_pointer(entry, 0, 58, 0x1df1a50, operation_failure)) {
                                    return false;
                                }

                                return true;
                            },
                                operation_failure);
                        })) {
                            return false;
                        }
                        if (std::optional<View> validated_view; !array(c,
                                v,
                                8,
                                1,
                                16,
                                false,
                                0x1e93350,
                                validated_view,
                                operation_failure,
                                [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                            return delayed_signed(c,
                                row,
                                8,
                                0,
                                16,
                                0x1e929e0,
                                0x1e928e0,
                                [](Context &c, View entry, diagnostics::Failure &operation_failure) -> bool {
                                if (!string_field(c, entry, 0, 0x1e928e0, operation_failure)) {
                                    return false;
                                }

                                return true;
                            },
                                operation_failure);
                        })) {
                            return false;
                        }

                        return true;
                    })) {
                        return false;
                    }

                } else if (kind == 4) {
                    std::uint64_t read_2;
                    if (!c.field<std::uint64_t>(header, 8, read_2, operation_failure, 0x1e911a0)) {
                        return false;
                    }
                    if (read_2) {
                        std::uint32_t read_1;
                        if (!c.field<std::uint32_t>(header, 64, read_1, operation_failure, 0x1e911a0)) {
                            return false;
                        }
                        std::optional<View> operation_checked;
                        if (!array(c, header, 8, read_1, 1, false, 0x1e911a0, operation_checked, operation_failure)) {
                            return false;
                        }
                    }

                    if (!c.asset_pointer(header, 32, 193, 0x1ddf750, operation_failure)) {
                        return false;
                    }

                } else if (kind == 236) {
                    if (!c.asset_pointer(header, 32, 207, 0x1eba630, operation_failure)) {
                        return false;
                    }

                } else if (kind == 208) {
                    if (!c.asset_pointer(header, 16, 186, 0x1ebbd40, operation_failure)) {
                        return false;
                    }

                } else if (kind == 145) {
                    if (!c.asset_pointer(header, 0, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }

                    if (!c.asset_pointer(header, 8, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }

                    for (const auto at : {56, 64, 72}) {
                        if (!string_field(c, header, at, 0x1df82b0, operation_failure)) {
                            return false;
                        }
                    }
                } else if (kind == 124) {
                    std::uint16_t read_3;
                    if (!c.field<std::uint16_t>(header, 16, read_3, operation_failure, 0x1ef8f00)) {
                        return false;
                    }
                    std::optional<View> operation_checked;
                    if (!reference_array(c,
                            header,
                            8,
                            read_3,
                            8,
                            false,
                            0x1ef8f00,
                            {},
                            false,
                            operation_checked,
                            operation_failure)) {
                        return false;
                    }

                } else {
                    std::uint64_t read_5;
                    if (!c.field<std::uint64_t>(header, 16, read_5, operation_failure, 0x1ef3b30)) {
                        return false;
                    }
                    if (read_5) {
                        std::uint32_t read_4;
                        if (!c.field<std::uint32_t>(header, 8, read_4, operation_failure, 0x1ef3b30)) {
                            return false;
                        }
                        std::optional<View> operation_checked;
                        if (!reference_array(c,
                                header,
                                16,
                                read_4 + 1u,
                                1,
                                false,
                                0x1ef3b30,
                                {},
                                false,
                                operation_checked,
                                operation_failure)) {
                            return false;
                        }
                    }
                }

                return true;
            }, operation_failure);
        }
        if (ctx.kind == 44 || ctx.kind == 45 || ctx.kind == 53) {
            const auto kind = ctx.kind;
            const bool nvt_image = kind == 53 && ctx.alternative(WireLayout::postfx_nvt_image);
            std::pair<View, bool> read_2;
            if (!ctx.read(kind == 44 ? 24 : kind == 45 ? 32 : nvt_image ? 376 : 352, read_2, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_2;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                if (kind != 53) {
                    if (!c.asset_pointer(header, kind == 44 ? 16 : 8, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }

                } else if (nvt_image) {
                    if (!c.asset_pointer(header, 0x110, 14, 0x1e29540, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        if (ctx.kind == 14) {
            constexpr auto reader = 0x1e30410;
            std::pair<View, bool> read_3;
            if (!ctx.read(64, read_3, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_3;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                // 根字段的原编码由 image 提供方确认。已知的源槽留在各自根偏移。
                constexpr std::tuple<std::size_t, std::size_t, std::string_view> scalars[] = {{0x10, 4, "word_10"},
                    {0x14, 4, "flags"},
                    {0x18, 4, "resident_bytes"},
                    {0x20, 2, "width"},
                    {0x22, 2, "height"},
                    {0x24, 2, "depth"},
                    {0x26, 2, "array_layers"},
                    {0x28, 2, "optional_buffer_bytes"},
                    {0x2a, 1, "internal_format"},
                    {0x2b, 1, "word_2b"},
                    {0x2c, 1, "mip_count"},
                    {0x2e, 1, "stream_count_word"}};
                for (const auto &[at, width, name] : scalars) {
                    c.observe_field(header,
                        at,
                        {.kind = ObservedField::Kind::unsigned_integer,
                            .width = width,
                            .reader = reader,
                            .name = name});
                }
                std::uint8_t flags;
                if (!c.field<std::uint8_t>(header, 0x14, flags, operation_failure, 0x1e30410)) {
                    return false;
                }
                std::uint16_t optional;
                if (!c.field<std::uint16_t>(header, 0x28, optional, operation_failure, 0x1e30410)) {
                    return false;
                }
                std::uint8_t count;
                if (!c.field<std::uint8_t>(header, 0x2e, count, operation_failure, 0x1e30410)) {
                    return false;
                }
                std::uint32_t pixels;
                if (!c.field<std::uint32_t>(header, 0x18, pixels, operation_failure, 0x1e301c0)) {
                    return false;
                }
                if (std::optional<View> validated_view; !array(c,
                        header,
                        8,
                        (flags & 0x40) ? optional : 0,
                        1,
                        true,
                        0x1e30410,
                        validated_view,
                        operation_failure)) {
                    return false;
                }
                c.set_array_count_source(header, 8, 0x28, 2, 1);
                c.describe_field(header, 8, "optional_buffer", "flags bit 6 set: u16(+0x28); otherwise 0");
                std::optional<View> streams;
                if (!array(c, header, 0x30, count & 15, 24, false, reader, streams, operation_failure)) {
                    return false;
                }
                if (c.capture_fields && streams && streams->size == std::size_t(count & 15) * 24) {
                    for (std::size_t at = 0; at < streams->size; at += 24) {
                        c.observe_field(*streams,
                            at,
                            {.kind = ObservedField::Kind::unsigned_integer,
                                .width = 8,
                                .reader = reader,
                                .name = "stream_key"});
                        c.observe_field(*streams,
                            at + 16,
                            {.kind = ObservedField::Kind::unsigned_integer,
                                .width = 8,
                                .reader = reader,
                                .name = "packed_word"});
                    }
                }
                c.set_array_count_source(header, 0x30, 0x2e, 1, 8);
                c.describe_field(header, 0x30, "streams", "u8(+0x2E) & 0x0F");
                c.observe_field(
                    header, 0x38, {.kind = ObservedField::Kind::reference, .width = 8, .reader = 0x1e301c0});
                if (!(flags & 4)) {
                    if (!c.with_stream(1, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                        std::optional<View> operation_checked;
                        return array(
                            c, header, 0x38, pixels, 1, false, 0x1e301c0, operation_checked, operation_failure);
                    }, operation_failure)) {
                        return false;
                    }
                }
                c.set_array_count_source(header, 0x38, 0x18, 4, 16);
                c.describe_field(header,
                    0x38,
                    "resident",
                    "flags bit 2 clear: stream 1, u32(+0x18)",
                    (flags & 4) ? "No inline resident bytes" : "Inline resident branch");

                return true;
            }, operation_failure);
        }
        if (ctx.kind == 13) {
            const bool alternate = ctx.alternative(WireLayout::techniqueset);
            std::pair<View, bool> read_4;
            if (!ctx.read(alternate ? 72 : 80, read_4, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_4;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::size_t count = 0;
                for (std::size_t at = 0x18; at <= (alternate ? 0x30 : 0x38); at += 8) {
                    std::uint64_t read_1;
                    if (!c.field<std::uint64_t>(header, at, read_1, operation_failure, 0x1edd6b0)) {
                        return false;
                    }
                    count += std::popcount(read_1);
                }
                std::optional<View> operation_checked;
                const auto loaded = array(c,
                    header,
                    alternate ? 0x38 : 0x40,
                    count,
                    8,
                    true,
                    0x1edd6b0,
                    operation_checked,
                    operation_failure,
                    [&](Context &c, View slot, diagnostics::Failure &operation_failure) -> bool {
                    if (std::optional<View> validated_view; !array(c,
                            slot,
                            0,
                            1,
                            168,
                            true,
                            0x1edd280,
                            validated_view,
                            operation_failure,
                            [&](Context &c, View value, diagnostics::Failure &operation_failure) -> bool {
                        if (!technique(c, value, alternate, operation_failure)) {
                            return false;
                        }

                        return true;
                    })) {
                        return false;
                    }
                    return true;
                });
                if (loaded) {
                    c.describe_field(header,
                        alternate ? 0x38 : 0x40,
                        "techniques",
                        alternate ? "sum popcount(u64(+0x18..+0x30))" : "sum popcount(u64(+0x18..+0x38))",
                        alternate ? "72-byte root" : "80-byte root");
                }
                return loaded;
            }, operation_failure);
        }
        if (ctx.kind == 186) {
            std::pair<View, bool> read_5;
            if (!ctx.read(64, read_5, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_5;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t flags;
                if (!c.field<std::uint8_t>(header, 0x30, flags, operation_failure, 0x1ebcf50)) {
                    return false;
                }
                std::uint32_t bytes;
                if (!c.field<std::uint32_t>(header, 0x18, bytes, operation_failure, 0x1ebcf50)) {
                    return false;
                }
                if (!(flags & 0x18)) {
                    View read_1;
                    if (!c.subview(header, 8, 16, read_1, operation_failure, 0x1ebcf50)) {
                        return false;
                    }
                    if (!read_buffer(c, read_1, operation_failure)) {
                        return false;
                    }

                } else {
                    std::optional<View> operation_checked;
                    if (!array(c, header, 0x10, bytes, 1, true, 0x1ebcf50, operation_checked, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
        if (ctx.kind == 115) {
            std::pair<View, bool> read_6;
            if (!ctx.read(32, read_6, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_6;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(header, 8, read_1, operation_failure, 0x1f26860)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(header, 12, read_2, operation_failure, 0x1f26860)) {
                    return false;
                }
                const auto bytes = read_1, count = read_2;
                if (std::optional<View> validated_view;
                    !array(c, header, 0x10, bytes, 1, false, 0x1f26860, validated_view, operation_failure)) {
                    return false;
                }
                if (std::optional<View> validated_view;
                    !array(c, header, 0x18, count, 8, true, 0x1f26860, validated_view, operation_failure)) {
                    return false;
                }

                return true;
            }, operation_failure);
        }
        if (const auto leaf = std::ranges::find(leaves, ctx.kind, &LeafLayout::kind); leaf != std::end(leaves)) {
            const auto size = leaf->expanded_size && ctx.alternative(WireLayout::expanded_scalar_roots)
                ? leaf->expanded_size
                : leaf->alternate_size && ctx.alternative(WireLayout::scalar_roots) ? leaf->alternate_size
                                                                                    : leaf->size;
            std::pair<View, bool> read_7;
            if (!ctx.read(size, read_7, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_7;
            if (recurse) {
                if (!ctx.with_stream(15, [](Context &, diagnostics::Failure &operation_failure) -> bool {
                    return true;
                }, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        if (const auto reader = std::ranges::find(raw_readers, ctx.kind, &RawReader::kind);
            reader != std::end(raw_readers)) {
            std::pair<View, bool> read_8;
            if (!ctx.read(reader->size, read_8, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_8;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &parent, diagnostics::Failure &operation_failure) -> bool {
                return parent.with_stream(
                    reader->stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto &a : reader->arrays) {
                        std::uint64_t read_1;
                        if (!c.field<std::uint64_t>(header, a.slot, read_1, operation_failure, reader->rva)) {
                            return false;
                        }
                        if (!read_1) {
                            c.observe_field(header,
                                a.slot,
                                {.kind = ObservedField::Kind::array,
                                    .width = 8,
                                    .reader = reader->rva,
                                    .count_offset = a.count_at,
                                    .count_width = 4,
                                    .branch = "Null slot"});
                            continue;
                        }

                        std::size_t count = 0;
                        if (a.signed_count) {
                            std::int32_t value;
                            if (!c.field<std::int32_t>(header, a.count_at, value, operation_failure, reader->rva)) {
                                return false;
                            }
                            count = static_cast<std::size_t>(static_cast<std::int64_t>(value));
                        } else {
                            std::uint32_t value;
                            if (!c.field<std::uint32_t>(header, a.count_at, value, operation_failure, reader->rva)) {
                                return false;
                            }
                            count = value;
                        }
                        std::optional<View> operation_checked;
                        // MP 1D46440请求36N；SP 1E61240及既有布局为32N。
                        // 空载荷不引入不可区分的备选解释。
                        const auto stride = ctx.kind == 235 && count && c.alternative(WireLayout::sound_filter_stride36)
                            ? std::size_t{36}
                            : a.stride;
                        if (!reference_array(c,
                                header,
                                a.slot,
                                count,
                                stride,
                                a.gated,
                                reader->rva,
                                {},
                                false,
                                operation_checked,
                                operation_failure)) {
                            return false;
                        }
                        c.set_array_count_source(header, a.slot, a.count_at, 4);
                    }
                    return true;
                }, operation_failure);
            }, operation_failure);
        }
        if (ctx.kind == 55 || ctx.kind == 239) {
            const auto rva = ctx.kind == 55 ? 0x1e5df10 : 0x1e5dac0;
            std::pair<View, bool> read_9;
            if (!ctx.read(16, read_9, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_9;
            if (recurse) {
                if (!ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    return string_field(c, header, 8, rva, operation_failure);
                }, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        if (ctx.kind == 63) {
            std::pair<View, bool> read_10;
            if (!ctx.read(32, read_10, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_10;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t compressed;
                if (!c.field<std::int32_t>(header, 0xc, compressed, operation_failure, 0x1e9a370)) {
                    return false;
                }
                std::int32_t plain;
                if (!c.field<std::int32_t>(header, 0x10, plain, operation_failure, 0x1e9a370)) {
                    return false;
                }
                const auto length =
                    compressed ? compressed : std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(plain) + 1);
                if (length < 0) {
                    operation_failure = c.failure(0x1e9a370,
                        0xc,
                        "invalid_input",
                        qcodex::localization::message("message.readers.negative_serialized_byte_length"));
                    return false;
                }
                std::optional<View> operation_checked;
                return array(c,
                    header,
                    0x18,
                    static_cast<std::size_t>(length),
                    1,
                    false,
                    0x1e9a370,
                    operation_checked,
                    operation_failure);
            }, operation_failure);
        }
        if (ctx.kind == 70) {
            std::pair<View, bool> read_11;
            if (!ctx.read(40, read_11, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_11;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t tag;
                if (!c.field<std::uint8_t>(header, 0xd, tag, operation_failure, 0x1e77900)) {
                    return false;
                }
                if (tag > 1) {
                    return true;
                }
                std::uint32_t count;
                if (!c.field<std::uint32_t>(header, 0x14, count, operation_failure, 0x1e77900)) {
                    return false;
                }
                std::optional<View> operation_checked;
                return array(c,
                    header,
                    0x20,
                    count,
                    8,
                    false,
                    0x1e77900,
                    operation_checked,
                    operation_failure,
                    tag == 0 ? Child{[](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!string_field(c, row, 0, 0x1e07a10, operation_failure)) {
                        return false;
                    }

                    return true;
                }}
                             : Child{});
            }, operation_failure);
        }
        if (ctx.kind == 116) {
            std::pair<View, bool> read_12;
            if (!ctx.read(24, read_12, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_12;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!c.field<std::uint64_t>(header, 8, read_1, operation_failure, 0x1e5a000)) {
                    return false;
                }
                if (!read_1) {
                    return true;
                }

                std::int32_t count;
                if (!c.field<std::int32_t>(header, 0x10, count, operation_failure, 0x1e5a000)) {
                    return false;
                }
                if (count < 0) {
                    operation_failure = c.failure(0x1e5a000,
                        0x10,
                        "invalid_input",
                        qcodex::localization::message("message.particles.negative_signed_field_array_count"));
                    return false;
                }
                std::optional<View> operation_checked;
                return array(c,
                    header,
                    8,
                    static_cast<std::size_t>(count),
                    16,
                    false,
                    0x1e5a000,
                    operation_checked,
                    operation_failure,
                    [](Context &c, View row, diagnostics::Failure &operation_failure) -> bool {
                    if (!string_field(c, row, 0, 0x1e59ca0, operation_failure)) {
                        return false;
                    }

                    return true;
                });
            }, operation_failure);
        }
        operation_failure = ctx.failure(0x1f221d0,
            0,
            "migration_pending",
            qcodex::localization::message("message.readers.native_reader_has_not_yet_been_migrated_to_c"));
        return false;
    }
    bool walk_generated(Context &ctx, std::uint32_t kind, diagnostics::Failure &operation_failure) {
        if (!ctx.check(operation_failure)) {
            return false;
        }

        return ctx.with_recursion(0x1f221d0, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            const auto old_kind = c.kind;
            c.kind = kind;
            const auto index = c.data.assets.size();
            c.data.assets.push_back({kind, {}, false, {}});
            c.asset_stack.push_back(index);
            struct Restore {
                Context &c;
                std::uint32_t kind;
                ~Restore() {
                    c.asset_stack.pop_back();
                    c.kind = kind;
                }
            } restore{c, old_kind};
            if (!walk_reader(c, operation_failure)) {
                return false;
            }

            if (c.source_request_fields) {
                // 字段读取的局部 header 可供匿名内联引用使用，但未读尾部绝不提交原生完成/登记。
                return true;
            }
            if (!c.register_default_replacement(index, operation_failure)) {
                return false;
            }

            c.data.assets[index].success = true;
            c.data.assets[index].completion = c.completed_assets;
            if (!c.registry_asset_completed(index, operation_failure)) {
                return false;
            }

            ++c.completed_assets;

            return true;
        }, operation_failure);
    }
    bool walk_serialized(Context &ctx,
        std::uint32_t kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (rejects_top_level(kind)) {
            operation_failure = ctx.failure(kind >= 394 ? 0x1f22ab3 : 0x1f22abe,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.readers.top_level_asset_dispatch_explicitly_rejects_this_kind"));
            return false;
        }
        if (original_unimplemented(kind)) {
            operation_failure = ctx.failure(0x1f221d0,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.readers.original_asset_pointer_loader_is_not_translated"));
            return false;
        }
        if (!supports(kind)) {
            operation_failure = ctx.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message(
                    "message.readers.native_asset_pointer_reader_has_not_yet_been_migrated_to_c"));
            return false;
        }
        std::optional<View> read_1;
        if (!ctx.with_stream(1,
                [&](Context &c, std::optional<View> &operation_output, diagnostics::Failure &operation_failure)
                    -> bool {
            if (!key) {
                operation_output = std::optional<View>{};
                return true;
            }
            if ((key & name_mask) == name_mask) {
                const auto index = c.data.assets.size();
                if (!walk_generated(c, kind, operation_failure)) {
                    return false;
                }

                operation_output = c.data.assets[index].header;
                return true;
            }
            if ((key & name_mask) == 0x3fffffffffffffff) {
                View name;
                if (!c.cstring(name, operation_failure)) {
                    return false;
                }
                ByteSpan read_1;
                if (!c.bytes(name, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!name_identity(read_1, read_2, operation_failure, c.cancel)) {
                    return false;
                }
                std::optional<View> read_3;
                if (!c.find_completed(kind, read_2, read_3, operation_failure)) {
                    return false;
                }
                operation_output = std::move(read_3);
                return true;
            }
            std::optional<View> read_4;
            if (!c.find_completed(kind, key, read_4, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_4);
            return true;
        },
                read_1,
                operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
