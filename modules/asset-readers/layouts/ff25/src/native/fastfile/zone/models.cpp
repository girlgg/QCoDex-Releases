#include <qcodex/localization/message.hpp>
// Physical XModel/XAnim bodies from the frozen vm.rs serialization loaders.
#include "zone.hpp"
#include "../../model_record.hpp"
#include "auxiliary.hpp"
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool model_name_text(ByteSpan bytes, std::optional<std::string> &output, diagnostics::Failure &failure) {
        if (bytes.empty() || bytes.back() != 0 || bytes.size() > 1024) {
            failure = {"invalid_content",
                localization::message("message.source.model_name_has_an_invalid_termination_or_length")};
            return false;
        }
        const auto body = bytes.first(bytes.size() - 1);
        if (std::ranges::find(body, 0) != body.end()) {
            failure = {
                "invalid_content", localization::message("message.source.model_name_has_an_interior_terminator")};
            return false;
        }
        if (body.empty()) {
            output.reset();
            return true;
        }
        std::string name(body.begin(), body.end());
        std::wstring validated;
        if (!io::decode_utf8(name, validated, failure)) {
            failure = {"invalid_content", localization::message("message.source.model_name_is_not_utf_8")};
            return false;
        }
        output = std::move(name);
        return true;
    }
    namespace {
        template<class T>
        bool model_scalar(Context &context,
            View parent,
            std::size_t offset,
            T &value,
            diagnostics::Failure &failure,
            std::uint32_t rva) {
            if (!context.field<T>(parent, offset, value, failure, rva)) {
                return false;
            }
            context.observe_model_field(
                parent, offset, {iw_fastfile::ModelFieldRead::Kind::scalar, sizeof(T), 0, 0, 0, std::is_signed_v<T>});
            return true;
        }

        bool remap(Context &c, View, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.physical<std::uint32_t>(read_1, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_1);
            return true;
        }
        /** @brief 保留 XAnim 标识低字和紧随父数组的原生高字。 */
        bool animation_identifier(Context &c, View row, diagnostics::Failure &failure) {
            constexpr auto reader = 0x24da830;
            const auto low_slot = c.input.model_layouts->animation.identifier.at("source_low_word");
            std::uint32_t low, high;
            if (!c.field<std::uint32_t>(row, low_slot, low, failure, reader) ||
                !c.physical<std::uint32_t>(high, failure, reader, 0)) {
                return false;
            }
            c.edit(c.data.script_string_sources, {row.allocation, row.offset + low_slot}) =
                (std::uint64_t(high) << 32) | low;
            return true;
        }

        bool animation_event(Context &c, View row, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1f1bac0;
            const auto &layout = c.input.model_layouts->animation;
            std::uint32_t count;
            if (!remap(c, row, failure) || !c.field(row, layout.event.count_at("entries"), count, failure, reader)) {
                return false;
            }
            std::optional<View> child;
            return array(
                c, row, layout.event.at("entries"), count, layout.parameter.size, true, reader, child, failure, remap);
        }

        bool animation_stream(Context &c, View row, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->animation;
            return read_buffer_at(c,
                row,
                layout.stream.at("resident_slot"),
                layout.stream.at("declared_size"),
                layout.stream.at("source_word_08") + sizeof(std::uint32_t),
                layout.resident_mask,
                failure);
        }

        bool animation_auxiliary(Context &c, View row, diagnostics::Failure &failure) {
            constexpr auto reader = 0x1e1b770;
            const auto &layout = c.input.model_layouts->animation;
            for (const auto index : layout.auxiliary.read_order) {
                const auto field = animation_auxiliary_children[index];
                const auto &element = layout.auxiliary_rows[std::min(index, layout.auxiliary_rows.size() - 1)];
                std::uint32_t count;
                if (!model_scalar(c, row, layout.auxiliary.count_at(field), count, failure, reader)) {
                    return false;
                }
                std::optional<View> child;
                if (!array(c, row, layout.auxiliary.at(field), count, element.size, true, reader, child, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool animation_body(Context &c, View root, const AnimationLayout &layout, diagnostics::Failure &failure) {
            for (const auto index : layout.root.read_order) {
                const auto field = animation_children[index];
                const auto slot = layout.root.at(field);
                std::optional<View> child;
                switch (index) {
                case 0: {
                    constexpr auto reader = 0x1f1b770;
                    std::uint16_t count;
                    if (!c.field(root, layout.root.count_at(field), count, failure, reader) ||
                        !array(c,
                            root,
                            slot,
                            count,
                            layout.identifier.size,
                            true,
                            reader,
                            child,
                            failure,
                            animation_identifier)) {
                        return false;
                    }
                    break;
                }
                case 1: {
                    constexpr auto reader = 0x1f1b770;
                    std::uint8_t count;
                    if (!c.field(root, layout.root.count_at(field), count, failure, reader) ||
                        !array(
                            c, root, slot, count, layout.event.size, true, reader, child, failure, animation_event)) {
                        return false;
                    }
                    break;
                }
                case 2: {
                    constexpr auto reader = 0x1f1b770;
                    std::uint8_t count;
                    if (!c.field(root, layout.root.count_at(field), count, failure, reader) ||
                        !array(c,
                            root,
                            slot,
                            count,
                            layout.stream.size,
                            false,
                            reader,
                            child,
                            failure,
                            animation_stream)) {
                        return false;
                    }
                    break;
                }
                case 3:
                    if (!c.asset_pointer(root, slot, 358, 0x1f1bd20, failure)) {
                        return false;
                    }
                    break;
                case 4:
                    if (!array(c,
                            root,
                            slot,
                            1,
                            layout.auxiliary.size,
                            true,
                            0x1f1b4d0,
                            child,
                            failure,
                            animation_auxiliary)) {
                        return false;
                    }
                    break;
                case 5: {
                    constexpr auto reader = 0x1f1b4d0;
                    std::uint8_t count;
                    if (!c.field(root, layout.root.count_at(field), count, failure, reader) ||
                        !array(c,
                            root,
                            slot,
                            count,
                            layout.material.size,
                            false,
                            reader,
                            child,
                            failure,
                            [&](Context &ctx, View row, diagnostics::Failure &issue) {
                        return ctx.asset_pointer(row, layout.material.at("asset"), 10, 0x1dc1420, issue);
                    })) {
                        return false;
                    }
                    break;
                }
                }
            }
            return true;
        }
        bool skeleton(Context &c, View v, diagnostics::Failure &failure) {
            using Action = ModelSkeletonLayout::Action;
            using Count = ModelSkeletonLayout::Count;
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.skeletal;
            const auto &wire = layout.wire;
            c.observe_layout(v, wire.words);
            std::uint8_t ordinary, roots, group_a, group_b;
            std::uint16_t indexed, extra;
            if (!model_scalar(c, v, wire.at("ordinary_bone_count"), ordinary, failure, layout.reader) ||
                !model_scalar(c, v, wire.at("root_count"), roots, failure, layout.reader) ||
                !model_scalar(c, v, wire.at("count_02"), group_a, failure, layout.reader) ||
                !model_scalar(c, v, wire.at("count_03"), group_b, failure, layout.reader) ||
                !model_scalar(c, v, wire.at("indexed_count"), indexed, failure, layout.reader) ||
                !model_scalar(c, v, wire.at("extra_bone_count"), extra, failure, layout.reader)) {
                return false;
            }
            const auto total = std::size_t(ordinary) + extra;
            if (total < roots) {
                failure = c.failure(layout.reader,
                    wire.at("extra_bone_count"),
                    "invalid_input",
                    localization::message("message.models.component_count_expression_underflows"));
                return false;
            }
            const std::array<std::size_t, static_cast<std::size_t>(Count::size)> counts{
                0, ordinary, total, total - roots, indexed, group_a, group_b};
            for (const auto *child : layout.order) {
                if (child->action == Action::asset) {
                    if (!c.asset_pointer(v, child->slot, child->kind, child->rva, failure)) {
                        return false;
                    }
                    continue;
                }
                const auto count =
                    child->count == Count::fixed ? child->fixed_count : counts[static_cast<std::size_t>(child->count)];
                auto stride = child->stride;
                Child load;
                if (child->action == Action::components) {
                    stride = layouts.model_components->wire.size;
                    load = [&](Context &body, View row, diagnostics::Failure &issue) {
                        return read_feature_record(body, row, *layouts.model_components, issue);
                    };
                } else if (child->action == Action::animation_auxiliary) {
                    if (!layouts.animation_failure.code.empty()) {
                        failure = layouts.animation_failure;
                        return false;
                    }
                    stride = layouts.animation.auxiliary.size;
                    load = animation_auxiliary;
                }
                std::optional<View> data;
                if (!array(c, v, child->slot, count, stride, child->gated, child->rva, data, failure, load)) {
                    return false;
                }
            }
            return true;
        }
        /** @brief 消费私有模型碰撞描述，保留该来源的 asset 和 alias 绑定。 */
        bool physics(Context &c, View v, diagnostics::Failure &failure) {
            using namespace iw_fastfile;
            constexpr auto reader = 0x1f26f60;
            const auto &layout = c.input.model_layouts->physics_asset.model_collision;
            const auto &record = layout.record;
            std::uint8_t dependency_count, selector;
            if (!model_scalar(c, v, record.count_at("dependencies"), dependency_count, failure, reader) ||
                !model_scalar(c, v, record.at("selector"), selector, failure, reader)) {
                return false;
            }
            constexpr std::uint32_t rvas[] = {0x1e8b170, 0x1ed74c0, 0x1e8fa70};
            for (const auto step : record.read_order) {
                const auto offset = record.at(model_collision_children[step]);
                switch (static_cast<ModelCollisionChild>(step)) {
                case ModelCollisionChild::source:
                    if (!c.asset_pointer(v,
                            offset,
                            layout.source_kind(selector),
                            selector == layout.ragdoll_selector ? 0x1e99610 : 0x1e214d0,
                            failure)) {
                        return false;
                    }
                    break;
                case ModelCollisionChild::reference_10:
                case ModelCollisionChild::reference_18:
                case ModelCollisionChild::reference_20: {
                    const auto index = step - model_collision_first_reference;
                    if (!c.asset_pointer(v, offset, layout.references[index], rvas[index], failure)) {
                        return false;
                    }
                    break;
                }
                case ModelCollisionChild::dependencies: {
                    std::optional<View> target;
                    if (!array(c,
                            v,
                            offset,
                            dependency_count,
                            layout.dependency.size,
                            true,
                            reader,
                            target,
                            failure,
                            [&](Context &body, View row, diagnostics::Failure &issue) {
                        return body.asset_pointer(
                            row, layout.dependency.at("asset"), layout.dependency_kind, 0x1e03b30, issue);
                    },
                            layout.dependency_alignment)) {
                        return false;
                    }
                    break;
                }
                case ModelCollisionChild::tail: {
                    std::optional<View> target;
                    if (!array(c,
                            v,
                            offset,
                            1,
                            layout.tail.size,
                            true,
                            reader,
                            target,
                            failure,
                            {},
                            layout.tail_alignment)) {
                        return false;
                    }
                    break;
                }
                }
            }
            return true;
        }
        bool model(Context &c, View v, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.model;
            c.observe_layout(v, layout.words);
            std::uint8_t lod_count;
            if (!model_scalar(c, v, layout.count_at("lods"), lod_count, failure, 0x1f27260)) {
                return false;
            }
            const auto read_payload = [&](std::string_view name) {
                const auto &rule = layouts.model_payloads.find(name)->second;
                const auto at = layout.at(name);
                const auto *element = rule.element;
                Child load;
                if (element) {
                    load = [&](Context &body, View row, diagnostics::Failure &issue) {
                        return read_feature_record(body, row, *element, issue);
                    };
                }
                if (rule.build_element || rule.alternate) {
                    return auxiliary::deferred_array(c,
                        v,
                        at,
                        rule.gated,
                        rule.reader,
                        [&](Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                        if (rule.build_element && source.input.source_changelist == rule.changelist) {
                            element = rule.build_element;
                        } else if (rule.alternate && source.alternative(rule.alternate->first)) {
                            element = rule.alternate->second;
                        }
                        extent = {rule.fixed_count, element->wire.size};
                        return true;
                    },
                        load,
                        failure);
                }
                auto count = rule.fixed_count;
                const auto count_value = [&]<class T>() {
                    T value;
                    if (!model_scalar(c, v, rule.count_offset, value, failure, rule.reader)) {
                        return false;
                    }
                    count = value;
                    return true;
                };
                if ((rule.count_width == 1 && !count_value.operator()<std::uint8_t>()) ||
                    (rule.count_width == 2 && !count_value.operator()<std::uint16_t>()) ||
                    (rule.count_width == 4 && !count_value.operator()<std::uint32_t>())) {
                    return false;
                }
                std::optional<View> target;
                return array(c, v, at, count, rule.stride, rule.gated, rule.reader, target, failure, load);
            };
            const auto read_array =
                [&](std::size_t at, std::size_t count, std::size_t stride, bool gated, const Child &child = {}) {
                std::optional<View> target;
                return array(c, v, at, count, stride, gated, 0x1f27260, target, failure, child);
            };
            const auto read_asset = [&](std::string_view name) {
                const auto &rule = layouts.model_assets.find(name)->second;
                return c.asset_pointer(v, layout.at(name), rule.kind, rule.reader, failure);
            };
            const auto read_child = [&](ModelChild child) {
                switch (child) {
                case ModelChild::name: {
                    View slot;
                    return c.subview(v, layout.at("name"), 8, slot, failure, 0x1f27260) &&
                        string_field(c, slot, 0, 0x1e07a10, failure);
                }
                case ModelChild::block_58:
                    return read_array(layout.at("block_58"), 1, layouts.translation_scale_mask_bytes, true);
                case ModelChild::scriptable:
                    return read_asset("scriptable");
                case ModelChild::skeleton:
                    return read_array(layout.at("skeleton"), 1, layouts.skeletal.wire.size, true, skeleton);
                case ModelChild::physics: {
                    if (!layouts.physics_asset_failure.code.empty()) {
                        failure = layouts.physics_asset_failure;
                        return false;
                    }
                    const auto &collision = layouts.physics_asset.model_collision;
                    std::optional<View> target;
                    return array(c,
                        v,
                        layout.at("physics"),
                        1,
                        collision.record.size,
                        true,
                        0x1f27260,
                        target,
                        failure,
                        physics,
                        collision.alignment);
                }
                case ModelChild::character_collision_bounds:
                    return read_asset("character_collision_bounds");
                case ModelChild::packed_80:
                    return read_payload("packed_80");
                case ModelChild::materials:
                    return read_payload("materials");
                case ModelChild::lods:
                    return read_array(layout.at("lods"),
                        lod_count,
                        layouts.lod.size,
                        true,
                        [&](Context &ctx, View row, diagnostics::Failure &issue) {
                        return ctx.asset_pointer(row,
                            layouts.lod.at("surface_set"),
                            layouts.lod_surface.kind,
                            layouts.lod_surface.reader,
                            issue);
                    });
                case ModelChild::array_98:
                    return read_payload("array_98");
                case ModelChild::buffer_records:
                    return read_payload("buffer_records");
                case ModelChild::material_rows:
                    return read_payload("material_rows");
                case ModelChild::material_animation:
                    return read_asset("material_animation");
                case ModelChild::record_c0:
                    return read_payload("record_c0");
                case ModelChild::bounds:
                    return read_payload("bounds");
                case ModelChild::record_d0:
                    return read_payload("record_d0");
                }
                return false;
            };
            for (const auto step : layout.read_order) {
                const auto child = static_cast<ModelChild>(step);
                if (!read_child(child)) {
                    return false;
                }
                if (c.model_name_fields && child == ModelChild::name) {
                    return true;
                }
            }
            return true;
        }
    } // namespace
    bool models_supports(std::uint32_t kind) {
        return kind == 6 || kind == 8;
    }
    bool walk_model(Context &ctx, diagnostics::Failure &operation_failure) {
        const auto kind = ctx.kind;
        std::pair<View, bool> read_1;
        const auto &layouts = *ctx.input.model_layouts;
        if (kind == 8 && !layouts.failure.code.empty()) {
            operation_failure = layouts.failure;
            return false;
        }
        if (kind == 6 && !layouts.animation_failure.code.empty()) {
            operation_failure = layouts.animation_failure;
            return false;
        }
        const auto &animation = layouts.animation_for(ctx.input.source_changelist);
        const auto size = kind == 8 ? layouts.model.size : animation.root.size;
        if (!ctx.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [header, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        const auto child_stream = kind == 8 ? layouts.model.child_stream : animation.root.child_stream;
        return ctx.with_stream(child_stream, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (kind == 8) {
                if (!model(c, header, operation_failure)) {
                    return false;
                }

            } else {
                return animation_body(c, header, animation, operation_failure);
            }

            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
