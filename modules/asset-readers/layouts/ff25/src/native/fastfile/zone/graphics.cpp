#include <qcodex/localization/message.hpp>
// Physical material bodies from vm.rs and shader bodies from registry/misc;
// retain their serialized buffers, typed fields and source bindings.
#include "zone.hpp"
#include "../../model_record.hpp"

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
        template<class Count>
        bool shader_bytecode(Context &c,
            View record,
            const iw_fastfile::RecordLayout &layout,
            std::uint32_t rva,
            diagnostics::Failure &failure) {
            const auto slot = layout.at("bytecode");
            const auto length = layout.count_at("bytecode");
            return reference(
                c, record, slot, true, rva, [&](Context &ctx, Reference &ref, diagnostics::Failure &issue) {
                Count count;
                if (!ctx.field(record, length, count, issue, rva)) {
                    return false;
                }
                if constexpr (std::is_signed_v<Count>) {
                    if (count < 0) {
                        issue = ctx.failure(rva,
                            length,
                            "invalid_input",
                            localization::message("message.graphics.negative_signed_shader_byte_count"));
                        return false;
                    }
                }
                ctx.observe_field(record,
                    slot,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = static_cast<std::size_t>(count),
                        .stride = 1,
                        .reader = rva,
                        .count_offset = length,
                        .count_width = sizeof(Count),
                        .name = "bytecode"});
                std::pair<View, bool> body;
                View bound;
                return ctx.read(static_cast<std::size_t>(count), body, issue) &&
                    ctx.bind_reference(ref, body.first, bound, issue);
            }, failure);
        }

        bool shader_group(Context &c, View parent, std::size_t slot, diagnostics::Failure &failure) {
            const auto &layouts = c.input.model_layouts->techset_for(c.input.source_changelist);
            const auto &group = layouts.compute_group;
            const auto &variant = layouts.compute_variant;
            return fixed(c,
                parent,
                slot,
                group.size,
                true,
                0x1e094e0,
                failure,
                [&](Context &ctx, View header, diagnostics::Failure &issue) {
                ctx.observe_layout(header, group.words);
                for (const auto step : group.read_order) {
                    const auto at = group.at(compute_group_children[step]);
                    if (!fixed(ctx,
                            header,
                            at,
                            variant.size,
                            true,
                            0x1e098b0,
                            issue,
                            [&](Context &body, View view, diagnostics::Failure &child_issue) {
                        body.observe_layout(view, variant.words);
                        return shader_bytecode<std::int32_t>(body, view, variant, 0x1e08e60, child_issue);
                    })) {
                        return false;
                    }
                }
                return true;
            });
        }

        template<class ReadRecord>
        bool shader_table(Context &c,
            View root,
            const iw_fastfile::RecordLayout &layout,
            std::string_view table,
            std::uint32_t rva,
            std::uint32_t table_rva,
            ReadRecord read_record,
            diagnostics::Failure &failure) {
            const auto &row = c.input.model_layouts->techset.record_slot;
            const auto slot = layout.at(table);
            const auto count_at = layout.count_at(table);
            return reference(c, root, slot, true, rva, [&](Context &ctx, Reference &ref, diagnostics::Failure &issue) {
                std::uint32_t count;
                std::size_t size;
                if (!ctx.field(root, count_at, count, issue, rva) ||
                    !ctx.checked_size(count, row.size, size, issue, table_rva, count_at)) {
                    return false;
                }
                ctx.observe_field(root,
                    slot,
                    {.kind = ObservedField::Kind::array,
                        .width = 8,
                        .count = count,
                        .stride = row.size,
                        .reader = table_rva,
                        .count_offset = count_at,
                        .count_width = 4,
                        .name = table});
                std::pair<View, bool> body;
                View values;
                if (!ctx.read(size, body, issue) || !ctx.bind_reference(ref, body.first, values, issue)) {
                    return false;
                }
                if (body.second) {
                    for (std::size_t index = 0; index < count; ++index) {
                        View item;
                        if (!ctx.check(issue) ||
                            !ctx.subview(values, index * row.size, row.size, item, issue, table_rva) ||
                            !read_record(ctx, item, row.at("field_00"), issue)) {
                            return false;
                        }
                        ctx.observe_layout(item, row.words);
                    }
                }
                return true;
            }, failure);
        }

        bool compute_shader(Context &c, View root, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->techset.compute;
            for (const auto step : layout.read_order) {
                const auto field = compute_shader_children[step];
                const bool read = field == "groups"
                    ? shader_table(c, root, layout, field, 0x1e092e0, 0x1e092e0, shader_group, failure)
                    : shader_group(c, root, layout.at(field), failure);
                if (!read) {
                    return false;
                }
            }
            return true;
        }

        bool shader_library(Context &c, View root, diagnostics::Failure &failure) {
            const auto &layouts = c.input.model_layouts->techset_for(c.input.source_changelist);
            const auto &layout = layouts.library;
            const auto &candidate = layouts.library_candidate;
            const auto read_candidate = [&](Context &ctx, View row, std::size_t at, diagnostics::Failure &issue) {
                return fixed(ctx,
                    row,
                    at,
                    candidate.size,
                    true,
                    0x1e5c9e0,
                    issue,
                    [&](Context &body, View view, diagnostics::Failure &child_issue) {
                    body.observe_layout(view, candidate.words);
                    return shader_bytecode<std::uint32_t>(body, view, candidate, 0x1e5c8e0, child_issue);
                });
            };
            for (const auto step : layout.read_order) {
                const auto field = library_shader_children[step];
                const bool read = field == "bytecode"
                    ? shader_bytecode<std::uint32_t>(c, root, layout, 0x1e5c5e0, failure)
                    : shader_table(c, root, layout, field, 0x1e5c5e0, 0x1e5c9e0, read_candidate, failure);
                if (!read) {
                    return false;
                }
            }
            return true;
        }
        bool material(Context &c,
            View view,
            const MaterialLayout &root,
            const MaterialLayouts &layouts,
            diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e6b4d0;
            std::uint64_t discriminator;
            std::uint8_t textures, constants, images, values;
            if (!c.field(view, root.at("technique_discriminator"), discriminator, failure, reader) ||
                !c.field(view, root.count_at("table_28"), textures, failure, reader) ||
                !c.field(view, root.count_at("table_38"), constants, failure, reader) ||
                !c.field(view, root.count_at("images"), images, failure, reader) ||
                !c.field(view, root.count_at("values"), values, failure, reader)) {
                return false;
            }
            const auto decal = discriminator == layouts.decal_discriminator;
            for (const auto index : root.read_order) {
                const auto slot = root.at(material_children[index]);
                std::optional<View> target;
                switch (static_cast<MaterialChild>(index)) {
                case MaterialChild::technique:
                    if (!c.asset_pointer(view, slot, decal ? 125 : 13, decal ? 0x1e2ba70 : 0x1e6d300, failure)) {
                        return false;
                    }
                    break;
                case MaterialChild::textures:
                    if (!array(c, view, slot, textures, layouts.binding.size, true, reader, target, failure)) {
                        return false;
                    }
                    break;
                case MaterialChild::images:
                    if (!array(c,
                            view,
                            slot,
                            images,
                            layouts.image.size,
                            true,
                            reader,
                            target,
                            failure,
                            [&](Context &ctx, View row, diagnostics::Failure &issue) {
                        return ctx.asset_pointer(row, layouts.image.at("asset"), 14, 0x1dc1680, issue);
                    })) {
                        return false;
                    }
                    break;
                case MaterialChild::constants:
                    if (!array(c, view, slot, constants, layouts.binding.size, true, reader, target, failure)) {
                        return false;
                    }
                    break;
                case MaterialChild::values:
                    if (!array(c, view, slot, values, layouts.value.size, true, reader, target, failure)) {
                        return false;
                    }
                    break;
                case MaterialChild::state:
                    if (!c.with_stream(layouts.state_stream, [&](Context &ctx, diagnostics::Failure &issue) {
                        return array(ctx, view, slot, 1, layouts.state.size, true, reader, target, issue);
                    }, failure)) {
                        return false;
                    }
                    break;
                case MaterialChild::movie:
                    if (!c.asset_pointer(view, slot, 171, 0x1dfd150, failure)) {
                        return false;
                    }
                    break;
                }
            }
            return true;
        }
    } // namespace
    bool graphics_supports(std::uint32_t kind) {
        return kind == 10 || kind == 11 || kind == 12;
    }
    bool walk_graphics(Context &ctx, diagnostics::Failure &operation_failure) {
        const auto kind = ctx.kind;
        const MaterialLayouts *layouts = nullptr;
        const iw_fastfile::RecordLayout *configured_root = nullptr;
        const MaterialLayout *material_root = nullptr;
        if (kind == 10) {
            const auto &profile = *ctx.input.model_layouts;
            if (!profile.material_failure.code.empty()) {
                operation_failure = profile.material_failure;
                return false;
            }
            layouts = &profile.material;
            const bool compact = ctx.input.source_changelist != layouts->root_changelist &&
                ctx.alternative(WireLayout::material_root112);
            material_root = compact ? &layouts->compact : &layouts->root;
            configured_root = material_root;
        } else if (kind == 11 || kind == 12) {
            const auto &profile = *ctx.input.model_layouts;
            if (!profile.techset_failure.code.empty()) {
                operation_failure = profile.techset_failure;
                return false;
            }
            const auto &techset = profile.techset_for(ctx.input.source_changelist);
            configured_root = kind == 11 ? &techset.compute : &techset.library;
        }
        std::pair<View, bool> read_1;
        if (!ctx.read(configured_root->size, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (kind == 11 || kind == 12) {
            ctx.observe_layout(header, configured_root->words);
        }
        return ctx.with_stream(
            configured_root->child_stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 10: {
                if (!material(c, header, *material_root, *layouts, operation_failure)) {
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
