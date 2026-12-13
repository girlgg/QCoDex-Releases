#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "tables.hpp"
#include "../../model_record.hpp"
#include <array>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        // Frozen original dispatcher has no physical loader for these registry kinds.
        // Top-level-only rejections (including nested kind137) remain separate below.
        bool original_unimplemented(std::uint32_t kind) {
            constexpr std::uint32_t kinds[] = {132, 188, 249, 394};
            return std::ranges::find(kinds, kind) != std::end(kinds);
        }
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
            std::size_t alignment,
            bool value_rows,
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
                    alignment,
                    gated,
                    ref,
                    operation_failure,
                    gated,
                    child && !value_rows ? ReferenceEffects::nested : ReferenceEffects::value)) {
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
            ctx.observe_model_field(parent, at, {iw_fastfile::ModelFieldRead::Kind::array, 8, count, stride});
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
        diagnostics::Failure &operation_failure,
        std::size_t alignment,
        bool value_rows) {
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
                alignment,
                value_rows,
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
                ctx, parent, at, read_count, stride, gated, rva, child, false, 1, false, read_1, operation_failure)) {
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
        if (kind == 3 || world_inputs_supports(kind) || feature_settings_supports(kind)) {
            return true;
        }
        return graphics_supports(kind) || structured_supports(kind) || models_supports(kind) || kind == 0 ||
            kind == 1 || kind == 2 || kind == 4 || kind == 5 || kind == 7 || kind == 13 || kind == 14 || kind == 63 ||
            kind == 76 || kind == 186 || std::ranges::find(scalar_root_kinds, kind) != std::end(scalar_root_kinds) ||
            std::ranges::find(array_root_kinds, kind) != std::end(array_root_kinds);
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
        const Child &child,
        std::size_t alignment) {
        ctx.observe_model_field(parent, at, {iw_fastfile::ModelFieldRead::Kind::array, 8, count, stride});
        ctx.observe_field(parent,
            at,
            {.kind = ObservedField::Kind::array, .width = 8, .count = count, .stride = stride, .reader = rva});
        std::optional<View> read_1;
        if (!reference_array(
                ctx, parent, at, count, stride, gated, rva, child, true, read_1, operation_failure, alignment)) {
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
    bool read_buffer_at(Context &c,
        View v,
        std::size_t slot,
        std::size_t count_offset,
        std::size_t flags_offset,
        std::uint32_t inline_mask,
        diagnostics::Failure &operation_failure) {
        if (c.buffer_descriptors.empty()) {
            operation_failure = c.failure(0x1e07020,
                0,
                "initialization_defect",
                qcodex::localization::message("message.readers.buffer_descriptor_stack_is_empty"));
            return false;
        }
        const auto descriptor = c.buffer_descriptors.back();
        std::uint32_t count;
        if (!c.field<std::uint32_t>(v, count_offset, count, operation_failure, 0x1e07020)) {
            return false;
        }
        std::uint32_t flags;
        if (!c.field<std::uint32_t>(v, flags_offset, flags, operation_failure, 0x1e07020)) {
            return false;
        }
        const auto body = [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            std::optional<View> operation_checked;
            return array(ctx,
                v,
                slot,
                flags & inline_mask ? count : 0,
                1,
                true,
                0x1e07020,
                operation_checked,
                operation_failure);
        };
        if (descriptor.stream < 16) {
            return c.with_stream(static_cast<std::uint32_t>(descriptor.stream), body, operation_failure);
        }
        return body(c, operation_failure);
    }

    bool read_buffer(Context &c, View v, diagnostics::Failure &operation_failure) {
        const auto &layout = *c.input.model_layouts;
        if (!layout.feature_failure.code.empty()) {
            operation_failure = layout.feature_failure;
            return false;
        }
        return read_feature_record(c, v, layout.features.records.at("StreamBufferDescriptor"), operation_failure);
    }
    namespace {
        void observe_techset_scalars(Context &context,
            View view,
            const iw_fastfile::RecordLayout &layout,
            std::span<const std::string_view> slots) {
            for (const auto &word : layout.words) {
                if (word.width > sizeof(std::uint64_t) || word.alignment_padding ||
                    std::ranges::find(slots, word.name) != slots.end()) {
                    continue;
                }
                const auto kind = word.format == "f32 LE" && word.width == 4 ? ObservedField::Kind::floating_point
                    : word.format.starts_with('i')                           ? ObservedField::Kind::signed_integer
                                                                             : ObservedField::Kind::unsigned_integer;
                context.observe_field(view, word.offset, {.kind = kind, .width = word.width, .name = word.name});
            }
        }

        bool technique(Context &c,
            View view,
            const TechsetLayouts &layouts,
            const iw_fastfile::RecordLayout &shader,
            diagnostics::Failure &failure) {
            const auto &root = layouts.technique;
            observe_techset_scalars(c, view, root, technique_children);
            for (const auto index : root.read_order) {
                const auto field = technique_children[index];
                const auto slot = root.at(field);
                std::optional<View> target;
                if (index < std::size(technique_shader_stages)) {
                    if (!array(c,
                            view,
                            slot,
                            1,
                            shader.size,
                            true,
                            0x1edcc20,
                            target,
                            failure,
                            [&](Context &ctx, View descriptor, diagnostics::Failure &issue) {
                        if (!read_buffer_at(ctx,
                                descriptor,
                                shader.at("resident_slot"),
                                shader.at("storage"),
                                shader.at("storage") + sizeof(std::uint32_t),
                                layouts.resident_mask,
                                issue)) {
                            return false;
                        }
                        ctx.describe_field(descriptor, shader.at("resident_slot"), "resident_slot");
                        constexpr std::string_view slots[] = {"resident_slot"};
                        observe_techset_scalars(ctx, descriptor, shader, slots);
                        return true;
                    })) {
                        return false;
                    }
                } else {
                    const auto array_kind = index - std::size(technique_shader_stages);
                    const auto count_at = root.count_at(field);
                    std::uint8_t count;
                    if (!c.field(view, count_at, count, failure, 0x1e6cc00) ||
                        !array(c,
                            view,
                            slot,
                            count,
                            layouts.technique_arrays[array_kind].size,
                            array_kind != 0,
                            0x1e6cc00,
                            target,
                            failure)) {
                        return false;
                    }
                }
                c.describe_field(view, slot, field);
            }
            return true;
        }

        bool walk_techset(Context &ctx, diagnostics::Failure &failure) {
            const auto &profile = *ctx.input.model_layouts;
            if (!profile.techset_failure.code.empty()) {
                failure = profile.techset_failure;
                return false;
            }
            const auto &layouts = profile.techset_for(ctx.input.source_changelist);
            const auto alternate = ctx.alternative(WireLayout::techniqueset);
            const auto &root = alternate ? layouts.compact : layouts.root;
            const auto &shader = alternate ? layouts.shader_compact : layouts.shader;
            std::pair<View, bool> read;
            if (!ctx.read(root.size, read, failure)) {
                return false;
            }
            const auto [header, recurse] = read;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(root.child_stream, [&](Context &c, diagnostics::Failure &failure) {
                constexpr auto reader = 0x1edd6b0;
                constexpr std::string_view slots[] = {"techniques", "masks"};
                observe_techset_scalars(c, header, root, slots);
                std::size_t count = 0;
                const auto &masks = root.fields.find("masks")->second;
                for (std::size_t n = 0; n < masks.width; n += sizeof(std::uint64_t)) {
                    const auto offset = masks.offset + n;
                    std::uint64_t mask;
                    if (!c.field(header, offset, mask, failure, reader)) {
                        return false;
                    }
                    count += std::popcount(mask);
                    c.observe_field(header,
                        offset,
                        {.kind = ObservedField::Kind::unsigned_integer,
                            .width = sizeof(std::uint64_t),
                            .reader = reader});
                }
                const auto slot = root.at("techniques");
                std::optional<View> references;
                if (!array(c,
                        header,
                        slot,
                        count,
                        layouts.reference.size,
                        true,
                        reader,
                        references,
                        failure,
                        [&](Context &c, View reference, diagnostics::Failure &failure) {
                    std::optional<View> target;
                    if (!array(c,
                            reference,
                            layouts.reference.at("record"),
                            1,
                            layouts.technique.size,
                            true,
                            0x1edd280,
                            target,
                            failure,
                            [&](Context &c, View value, diagnostics::Failure &issue) {
                        return technique(c, value, layouts, shader, issue);
                    })) {
                        return false;
                    }
                    c.describe_field(reference, layouts.reference.at("record"), "record");
                    return true;
                })) {
                    return false;
                }
                c.describe_field(header, slot, "techniques", "Sum of mask popcounts");
                return true;
            }, failure);
        }
    } // namespace
    /** @brief 按所属根布局读取声效／视觉事件，并保留两种已核验的计数检查时机。 */
    static bool walk_physics_events(Context &ctx, diagnostics::Failure &failure) {
        const auto &profile = *ctx.input.model_layouts;
        if (!profile.physics_events_failure.code.empty()) {
            failure = profile.physics_events_failure;
            return false;
        }
        const auto &layouts = profile.physics_events;
        const bool visual = ctx.kind == 1;
        std::pair<View, bool> record;
        if (!ctx.read(layouts.root.size, record, failure)) {
            return false;
        }
        const auto [header, recurse] = record;
        if (!recurse) {
            return true;
        }
        return ctx.with_stream(layouts.root.child_stream, [&](Context &c, diagnostics::Failure &failure) {
            std::optional<View> graph;
            return array(c,
                header,
                layouts.root.at("event_rules"),
                1,
                layouts.graph.size,
                false,
                visual ? 0x1e93180 : 0x1e92400,
                graph,
                failure,
                [&](Context &c, View rule_graph, diagnostics::Failure &failure) {
                for (const auto step : layouts.graph.read_order) {
                    const bool primary = step == 0;
                    const auto &layout = primary ? layouts.primary : layouts.secondary;
                    const auto &rows = layouts.rows(visual, primary);
                    const auto at = layouts.graph.at(iw_fastfile::event_graph_children[step]);
                    std::optional<View> block;
                    if (!array(c,
                            rule_graph,
                            at,
                            1,
                            layout.size,
                            false,
                            visual ? 0x1e93350 : 0x1e925d0,
                            block,
                            failure,
                            [&](Context &c, View group, diagnostics::Failure &failure) {
                        const auto slot = layout.at("records");
                        const auto count_at = layout.count_at("records");
                        if (visual) {
                            return delayed_signed(c,
                                group,
                                slot,
                                count_at,
                                rows.size,
                                primary ? 0x1e92d80 : 0x1e929e0,
                                primary ? 0x1e92d80 : 0x1e928e0,
                                [&](Context &c, View entry, diagnostics::Failure &failure) {
                                return primary
                                    ? c.asset_pointer(
                                          entry, rows.at("target"), layouts.visual_target, 0x1df1a50, failure)
                                    : string_field(c, entry, rows.at("value"), 0x1e928e0, failure);
                            },
                                failure);
                        }
                        const auto rva = primary ? 0x1e92000 : 0x1e91d00;
                        std::int32_t count;
                        if (!c.field<std::int32_t>(group, count_at, count, failure, rva)) {
                            return false;
                        }
                        if (count < 0) {
                            failure = c.failure(rva,
                                count_at,
                                "invalid_input",
                                localization::message("message.legacy-inputs.negative_serialized_array_count"));
                            return false;
                        }
                        std::optional<View> body;
                        Child read_row;
                        if (primary) {
                            read_row = [&](Context &c, View entry, diagnostics::Failure &failure) {
                                return c.asset_pointer(
                                    entry, rows.at("target"), layouts.sound_target, 0x1ddf750, failure);
                            };
                        }
                        return array(c, group, slot, count, rows.size, false, rva, body, failure, read_row);
                    })) {
                        return false;
                    }
                }
                return true;
            });
        }, failure);
    }

    bool walk_reader(Context &ctx, diagnostics::Failure &operation_failure) {
        if (original_unimplemented(ctx.kind)) {
            operation_failure = ctx.failure(0x1f221d0,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.readers.original_asset_pointer_loader_is_not_translated"));
            return false;
        }
        if (world_inputs_supports(ctx.kind)) {
            return walk_world_inputs(ctx, operation_failure);
        }
        if (feature_settings_supports(ctx.kind)) {
            return walk_feature_settings(ctx, operation_failure);
        }
        if (graphics_supports(ctx.kind)) {
            return walk_graphics(ctx, operation_failure);
        }
        if (ctx.kind == 7) {
            return walk_surfaces(ctx, operation_failure);
        }
        if (ctx.kind == 2) {
            return walk_physics_asset(ctx, operation_failure);
        }
        if (ctx.kind == 5) {
            return walk_physics_debug_data(ctx, operation_failure);
        }
        if (models_supports(ctx.kind)) {
            return walk_model(ctx, operation_failure);
        }
        if (ctx.kind == 76) {
            return walk_streaming_info(ctx, operation_failure);
        }
        if (structured_supports(ctx.kind)) {
            return walk_structured(ctx, operation_failure);
        }
        if (ctx.kind == 0 || ctx.kind == 1) {
            return walk_physics_events(ctx, operation_failure);
        }
        if (ctx.kind == 3 || ctx.kind == 4) {
            const auto &profile = *ctx.input.model_layouts;
            if (!profile.physics_fx_failure.code.empty()) {
                operation_failure = profile.physics_fx_failure;
                return false;
            }
            const auto &layouts = profile.physics_fx;
            const auto &layout = ctx.kind == 3 ? layouts.pipeline : layouts.shape;
            std::pair<View, bool> loaded;
            if (!ctx.read(layout.size, loaded, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = loaded;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(layout.child_stream, [&](Context &c, diagnostics::Failure &failure) {
                for (const auto step : layout.read_order) {
                    const auto field = iw_fastfile::physics_shape_children[step];
                    const auto at = layout.at(field);
                    if (field == "tag0_payload") {
                        constexpr auto reader = 0x1e911a0;
                        std::uint64_t token;
                        if (!c.field(header, at, token, failure, reader)) {
                            return false;
                        }
                        if (token) {
                            std::uint32_t size;
                            std::optional<View> target;
                            if (!c.field(header, layout.count_at(field), size, failure, reader) ||
                                !array(c,
                                    header,
                                    at,
                                    size,
                                    1,
                                    false,
                                    reader,
                                    target,
                                    failure,
                                    {},
                                    layouts.payload_alignment)) {
                                return false;
                            }
                        }
                    } else if (!c.asset_pointer(header, at, layouts.sound_target, 0x1ddf750, failure)) {
                        return false;
                    }
                }
                return true;
            }, operation_failure);
        }
        if (ctx.kind == 14) {
            constexpr auto reader = 0x1e30410;
            constexpr auto resident_reader = 0x1e301c0;
            const auto &layouts = *ctx.input.model_layouts;
            if (!layouts.image_failure.code.empty()) {
                operation_failure = layouts.image_failure;
                return false;
            }
            const auto &image = layouts.image;
            const auto &layout = image.root;
            const auto &wire = image.coordinates;
            std::pair<View, bool> root;
            if (!ctx.read(layout.size, root, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = root;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(layout.child_stream, [&](Context &c, diagnostics::Failure &operation_failure) {
                for (const auto &field : layout.words) {
                    if (field.alignment_padding || field.width > 8 || field.offset == wire.asset_key ||
                        std::ranges::find(wire.source_slots, field.offset) != wire.source_slots.end()) {
                        continue;
                    }
                    const auto kind = field.format == "f32 LE" && field.width == 4 ? ObservedField::Kind::floating_point
                        : field.format.starts_with('i')                            ? ObservedField::Kind::signed_integer
                                                        : ObservedField::Kind::unsigned_integer;
                    c.observe_field(header,
                        field.offset,
                        {.kind = kind, .width = field.width, .reader = reader, .name = field.name});
                }
                const auto optional_count = layout.count_at("optional_buffer");
                std::uint8_t flags, count;
                std::uint16_t optional;
                std::uint32_t pixels;
                if (!c.field<std::uint8_t>(header, wire.flags, flags, operation_failure, reader) ||
                    !c.field<std::uint16_t>(header, optional_count, optional, operation_failure, reader) ||
                    !c.field<std::uint8_t>(header, wire.stream_count, count, operation_failure, reader) ||
                    !c.field<std::uint32_t>(header, wire.resident_bytes, pixels, operation_failure, resident_reader)) {
                    return false;
                }
                const auto streams_count = count & wire.stream_count_mask;
                for (const auto step : layout.read_order) {
                    const auto at = wire.source_slots[step];
                    std::optional<View> bound;
                    if (step == 0) {
                        if (!array(c,
                                header,
                                at,
                                flags & image.optional_buffer_mask ? optional : 0,
                                1,
                                true,
                                reader,
                                bound,
                                operation_failure)) {
                            return false;
                        }
                        c.set_array_count_source(header, at, optional_count, 2, 1);
                        c.describe_field(header, at, "optional_buffer", image.count_descriptions[step]);
                    } else if (step == 1) {
                        if (!array(c,
                                header,
                                at,
                                streams_count,
                                wire.stream_stride,
                                false,
                                reader,
                                bound,
                                operation_failure)) {
                            return false;
                        }
                        if (c.capture_fields && bound &&
                            bound->size == std::size_t(streams_count) * wire.stream_stride) {
                            for (std::size_t offset = 0; offset < bound->size; offset += wire.stream_stride) {
                                for (const auto &field : image.stream.words) {
                                    if (!field.alignment_padding && field.width <= 8) {
                                        c.observe_field(*bound,
                                            offset + field.offset,
                                            {.kind = ObservedField::Kind::unsigned_integer,
                                                .width = field.width,
                                                .reader = reader,
                                                .name = field.name});
                                    }
                                }
                            }
                        }
                        c.set_array_count_source(header, at, wire.stream_count, 1, 8);
                        c.describe_field(header, at, "streams", image.count_descriptions[step]);
                    } else {
                        c.observe_field(header,
                            at,
                            {.kind = ObservedField::Kind::reference, .width = 8, .reader = resident_reader});
                        if (!(flags & wire.streamed_mask) &&
                            !c.with_stream(
                                image.resident_stream, [&](Context &c, diagnostics::Failure &operation_failure) {
                            return array(c, header, at, pixels, 1, false, resident_reader, bound, operation_failure);
                        }, operation_failure)) {
                            return false;
                        }
                        c.set_array_count_source(header, at, wire.resident_bytes, 4, 16);
                        c.describe_field(header,
                            at,
                            "resident",
                            image.count_descriptions[step],
                            flags & wire.streamed_mask ? "No inline resident bytes" : "Inline resident branch");
                    }
                }
                return true;
            }, operation_failure);
        }
        if (ctx.kind == 13) {
            return walk_techset(ctx, operation_failure);
        }
        if (ctx.kind == 186) {
            const auto &layouts = *ctx.input.model_layouts;
            if (!layouts.sound_failure.code.empty()) {
                operation_failure = layouts.sound_failure;
                return false;
            }
            const auto &sound = layouts.sound;
            const auto &storage = sound.storage(ctx.input.source_changelist);
            const auto &layout = sound.root;
            std::pair<View, bool> read_5;
            if (!ctx.read(layout.size, read_5, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_5;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(
                layout.child_stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::uint8_t flags;
                if (!c.field<std::uint8_t>(header, layout.at("source_flags"), flags, operation_failure, 0x1ebcf50)) {
                    return false;
                }
                std::uint32_t bytes;
                if (!c.field<std::uint32_t>(
                        header, layout.count_at("inline_token_or_resident_key"), bytes, operation_failure, 0x1ebcf50)) {
                    return false;
                }
                for (const auto step : layout.read_order) {
                    if (step == 0 && !(flags & storage.mask)) {
                        if (!read_buffer_at(c,
                                header,
                                layout.at("external_key_or_dataref_owner"),
                                layout.at("backing_size"),
                                layout.at("backing_flags"),
                                sound.backing_inline_mask,
                                operation_failure)) {
                            return false;
                        }
                    } else if (step == 1 && (flags & storage.mask)) {
                        std::optional<View> body;
                        if (!array(c,
                                header,
                                layout.at("inline_token_or_resident_key"),
                                bytes,
                                1,
                                true,
                                0x1ebcf50,
                                body,
                                operation_failure)) {
                            return false;
                        }
                    }
                }

                return true;
            }, operation_failure);
        }
        const auto &layouts = *ctx.input.model_layouts;
        if (std::ranges::find(scalar_root_kinds, ctx.kind) != std::end(scalar_root_kinds)) {
            if (!layouts.scalar_roots_failure.code.empty()) {
                operation_failure = layouts.scalar_roots_failure;
                return false;
            }
            const auto &leaf = layouts.scalar_roots.at(ctx.kind);
            const auto size = leaf.changelist && leaf.changelist == ctx.input.source_changelist ? leaf.build_size
                : leaf.expanded_size && ctx.alternative(WireLayout::expanded_scalar_roots)      ? leaf.expanded_size
                : leaf.alternate_size && ctx.alternative(WireLayout::scalar_roots)              ? leaf.alternate_size
                                                                                                : leaf.size;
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
        if (std::ranges::find(array_root_kinds, ctx.kind) != std::end(array_root_kinds)) {
            if (!layouts.array_roots_failure.code.empty()) {
                operation_failure = layouts.array_roots_failure;
                return false;
            }
            const auto &reader = layouts.array_roots.at(ctx.kind);
            std::pair<View, bool> read_8;
            if (!ctx.read(reader.size, read_8, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_8;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(15, [&](Context &parent, diagnostics::Failure &operation_failure) -> bool {
                return parent.with_stream(
                    reader.stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    for (const auto &a : reader.arrays) {
                        std::uint64_t read_1;
                        if (!c.field<std::uint64_t>(header, a.slot, read_1, operation_failure, reader.rva)) {
                            return false;
                        }
                        if (!read_1) {
                            c.observe_field(header,
                                a.slot,
                                {.kind = ObservedField::Kind::array,
                                    .width = 8,
                                    .reader = reader.rva,
                                    .count_offset = a.count_at,
                                    .count_width = 4,
                                    .branch = "Null slot"});
                            continue;
                        }

                        std::size_t count = 0;
                        if (a.signed_count) {
                            std::int32_t value;
                            if (!c.field<std::int32_t>(header, a.count_at, value, operation_failure, reader.rva)) {
                                return false;
                            }
                            count = static_cast<std::size_t>(static_cast<std::int64_t>(value));
                        } else {
                            std::uint32_t value;
                            if (!c.field<std::uint32_t>(header, a.count_at, value, operation_failure, reader.rva)) {
                                return false;
                            }
                            count = value;
                        }
                        std::optional<View> operation_checked;
                        // MP 1D46440请求36N；SP 1E61240及既有布局为32N。
                        // 空载荷不引入不可区分的备选解释。
                        const auto stride =
                            a.alternate_stride && count && c.alternative(WireLayout::sound_filter_stride36)
                            ? a.alternate_stride
                            : a.stride;
                        if (!reference_array(c,
                                header,
                                a.slot,
                                count,
                                stride,
                                a.gated,
                                reader.rva,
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
        if (ctx.kind == 63) {
            if (!layouts.rawfile_failure.code.empty()) {
                operation_failure = layouts.rawfile_failure;
                return false;
            }
            const auto &layout = layouts.rawfile;
            std::pair<View, bool> read_10;
            if (!ctx.read(layout.size, read_10, operation_failure)) {
                return false;
            }
            const auto [header, recurse] = read_10;
            if (!recurse) {
                return true;
            }
            return ctx.with_stream(
                layout.child_stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t compressed;
                if (!c.field<std::int32_t>(
                        header, layout.at("packed_length"), compressed, operation_failure, 0x1e9a370)) {
                    return false;
                }
                std::int32_t plain;
                if (!c.field<std::int32_t>(header, layout.at("plain_length"), plain, operation_failure, 0x1e9a370)) {
                    return false;
                }
                const auto length = compressed
                    ? compressed
                    : std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(plain) + layouts.rawfile_plain_suffix);
                if (length < 0) {
                    operation_failure = c.failure(0x1e9a370,
                        layout.at("packed_length"),
                        "invalid_input",
                        qcodex::localization::message("message.readers.negative_serialized_byte_length"));
                    return false;
                }
                std::optional<View> operation_checked;
                return array(c,
                    header,
                    layout.at("buffer"),
                    static_cast<std::size_t>(length),
                    1,
                    false,
                    0x1e9a370,
                    operation_checked,
                    operation_failure);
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
