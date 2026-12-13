#include <qcodex/localization/message.hpp>
#include "../../model_record.hpp"
#include "auxiliary.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool normalized_type(Context &c,
            View view,
            const iw_fastfile::RecordLayout::Field &field,
            std::uint32_t &kind,
            diagnostics::Failure &failure) {
            constexpr std::uint32_t rva = 0x23181f0;
            std::uint32_t hash;
            if (!c.field(view, field.offset, hash, failure, rva)) {
                return false;
            }
            const auto value = type_kind(hash);
            if (!value) {
                failure = c.failure(rva,
                    field.offset,
                    "semantic_unknown",
                    localization::message("message.streaming.dynamic_field_type_hash_is_absent_from_frozen_registry"));
                return false;
            }
            kind = *value;
            return true;
        }

        /// @brief 仅在原生资产类型有字符串语义时消耗字符串，索引模式保留未识别的标量值。
        bool mapped_name(Context &c, View row, const FeatureRecord &layout, diagnostics::Failure &failure) {
            const auto &type = layout.wire.fields.at("type");
            const auto &text = *layout.child("name_or_key");
            std::uint32_t kind;
            c.observe_layout(row, layout.wire.words);
            if (type.width == 2) {
                std::uint16_t index;
                if (!c.field(row, type.offset, index, failure, text.rva)) {
                    return false;
                }
                kind = index;
            } else if (!normalized_type(c, row, type, kind, failure)) {
                return false;
            }
            const auto &when = *text.condition;
            const auto selected = std::ranges::find(when.values, kind & when.mask) != when.values.end();
            return selected == when.invert || string_field(c, row, text.offset, text.rva, failure);
        }

        /** @brief 名称闭包只读取有盘面负载的资源。其余命名键在完整图读取时重新绑定。 */
        bool descriptor_asset(Context &c,
            View row,
            const FeatureRecord &layout,
            std::size_t offset,
            std::uint32_t rva,
            std::uint32_t kind,
            diagnostics::Failure &failure) {
            c.observe_layout(row, layout.wire.words);
            if (!c.source_request_fields) {
                return c.asset_pointer(row, offset, kind, rva, failure);
            }
            std::uint64_t key;
            if (!c.field(row, offset, key, failure, rva)) {
                return false;
            }
            const auto masked = key & name_mask;
            if (masked == name_mask || masked == 0x3fffffffffffffff) {
                failure = c.failure(rva,
                    offset,
                    "dependency_unresolved",
                    "Source request metadata follows an inline streaming resource");
                return false;
            }
            return true;
        }

        bool typed_assets(Context &c, View view, const FeatureRecord &layout, diagnostics::Failure &failure) {
            c.observe_layout(view, layout.wire.words);
            std::uint32_t kind;
            if (!normalized_type(c, view, layout.wire.fields.at("type"), kind, failure)) {
                return false;
            }
            const auto &array = *layout.child("assets");
            const auto &slot = *array.element;
            return read_feature_array(c, view, array, [&](Context &body, View row, diagnostics::Failure &issue) {
                return descriptor_asset(body,
                    row,
                    slot,
                    slot.wire.at("asset"),
                    static_cast<std::uint32_t>(slot.constants.at("reader_rva")),
                    kind,
                    issue);
            }, failure);
        }

        bool descriptor(Context &c, View view, const FeatureRecord &layout, diagnostics::Failure &failure) {
            c.observe_layout(view, layout.wire.words);
            for (std::size_t step = 0; step < layout.fields.size(); ++step) {
                const auto &field = layout.fields[step];
                if (field.name == "assets") {
                    const auto &slot = field.element->fields.front();
                    if (!read_feature_array(c, view, field, [&](Context &body, View row, diagnostics::Failure &issue) {
                        return descriptor_asset(body, row, *field.element, slot.offset, slot.rva, slot.kind, issue);
                    }, failure)) {
                        return false;
                    }
                } else if (field.name == "typed_assets") {
                    if (!read_feature_array(c, view, field, [&](Context &body, View row, diagnostics::Failure &issue) {
                        return typed_assets(body, row, *field.element, issue);
                    }, failure)) {
                        return false;
                    }
                } else if (!read_feature_step(c, view, layout, step, failure)) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 已物化的长度表与帧槽按原索引成对读取，只有内联帧消费物理字节。
        bool frame(Context &c,
            View row,
            const FeatureRecord &layout,
            std::optional<View> lengths,
            std::size_t length_stride,
            std::size_t index,
            diagnostics::Failure &failure) {
            constexpr std::uint32_t length_rva = 0x24d7120;
            const auto &data = *layout.child("data");
            c.observe_layout(row, layout.wire.words);
            std::uint64_t token;
            if (!c.field(row, data.offset, token, failure, data.rva)) {
                return false;
            }
            if (!token) {
                return true;
            }
            Reference reference;
            if (!c.reference_slot(row, data.offset, data.rva, token, failure) ||
                !c.begin_reference(token, data.alignment, data.gated, reference, failure)) {
                return false;
            }
            if (!reference.inline_data) {
                return true;
            }
            if (!lengths) {
                failure = c.failure(length_rva,
                    index * length_stride,
                    "input_missing",
                    localization::message("message.streaming.frame_length_is_absent_from_materialized_u16_array"));
                return false;
            }
            std::uint16_t count;
            std::size_t size;
            std::pair<View, bool> allocation;
            View bound;
            if (!c.field(*lengths, index * length_stride, count, failure, length_rva) ||
                !c.checked_size(count, data.stride, size, failure, data.rva, data.offset) ||
                !c.read(size, allocation, failure) || !c.bind_reference(reference, allocation.first, bound, failure)) {
                return false;
            }
            c.observe_field(row,
                data.offset,
                {.kind = ObservedField::Kind::array,
                    .width = sizeof(token),
                    .count = count,
                    .stride = data.stride,
                    .reader = data.rva});
            return c.finish_reference(reference, failure);
        }

        bool pose_pair(Context &c, View view, const FeatureRecord &layout, View pose, diagnostics::Failure &failure) {
            const auto &lengths = *layout.child("lengths");
            const auto &count_term = lengths.count_terms.front();
            std::uint32_t count;
            if (!c.field(pose, count_term.offset, count, failure, lengths.rva)) {
                return false;
            }
            c.observe_layout(view, layout.wire.words);
            std::optional<View> lengths_view;
            for (const auto &field : layout.fields) {
                if (field.name == "lengths") {
                    if (!array(c,
                            view,
                            field.offset,
                            count,
                            field.stride,
                            field.gated,
                            field.rva,
                            lengths_view,
                            failure,
                            {},
                            field.alignment)) {
                        return false;
                    }
                } else {
                    std::size_t index = 0;
                    std::optional<View> bound;
                    if (!array(c,
                            view,
                            field.offset,
                            count,
                            field.stride,
                            field.gated,
                            field.rva,
                            bound,
                            failure,
                            [&](Context &body, View row, diagnostics::Failure &issue) {
                        return frame(body, row, *field.element, lengths_view, lengths.stride, index++, issue);
                    },
                            field.alignment)) {
                        return false;
                    }
                }
            }
            return true;
        }

        bool embedded(Context &c, View parent, const FeatureField &field, View &body, diagnostics::Failure &failure) {
            if (!c.subview(parent, field.offset, field.element->wire.size, body, failure, field.rva)) {
                return false;
            }
            c.observe_embedded(parent, body, field.name);
            return true;
        }

        bool pose(Context &c, View view, const FeatureRecord &layout, diagnostics::Failure &failure) {
            for (std::size_t step = 0; step < layout.fields.size(); ++step) {
                const auto &field = layout.fields[step];
                if (field.action == FeatureAction::embedded) {
                    View pair;
                    if (!embedded(c, view, field, pair, failure) ||
                        !pose_pair(c, pair, *field.element, view, failure)) {
                        return false;
                    }
                } else if (!read_feature_step(c, view, layout, step, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool metadata(
            Context &c, View view, const FeatureRecord &layout, bool remainder, diagnostics::Failure &failure) {
            c.observe_layout(view, layout.wire.words);
            for (std::size_t step = 0; step < layout.fields.size(); ++step) {
                const auto &field = layout.fields[step];
                if (field.name == "pose") {
                    View body;
                    if (!embedded(c, view, field, body, failure) || !pose(c, body, *field.element, failure)) {
                        return false;
                    }
                } else if (field.name == "string_fields" || field.name == "asset_rows") {
                    if (!read_feature_array(c, view, field, [&](Context &body, View row, diagnostics::Failure &issue) {
                        return mapped_name(body, row, *field.element, issue);
                    }, failure)) {
                        return false;
                    }
                } else if (!read_feature_step(c, view, layout, step, failure)) {
                    return false;
                }
                if (!remainder && field.name == "extra_names") {
                    break;
                }
            }
            return true;
        }
    }

    bool walk_streaming_info(Context &c, diagnostics::Failure &failure) {
        const auto &profile = *c.input.model_layouts;
        if (!profile.feature_failure.code.empty()) {
            failure = profile.feature_failure;
            return false;
        }
        const auto &layout = profile.features.roots.at(76).for_build(c.input.source_changelist);
        const auto &directory = *layout.child("directory");
        const auto &synthetic = *layout.child("synthetic");
        std::pair<View, bool> root;
        if (!c.read(layout.wire.size, root, failure)) {
            return false;
        }
        const auto [header, recurse] = root;
        return !recurse || c.with_stream(layout.wire.child_stream, [&](Context &body, diagnostics::Failure &issue) {
            constexpr std::uint32_t header_rva = 0x1eda620;
            body.observe_layout(header, layout.wire.words);
            std::uint64_t directory_token, synthetic_token;
            if (!body.field(header, directory.offset, directory_token, issue, header_rva) ||
                !body.field(header, synthetic.offset, synthetic_token, issue, header_rva)) {
                return false;
            }
            const bool names_only = body.source_request_fields;
            if (names_only && !directory_token && !synthetic_token) {
                return true;
            }
            for (std::size_t step = 0; step < layout.fields.size(); ++step) {
                const auto &field = layout.fields[step];
                if (field.action == FeatureAction::embedded) {
                    View record;
                    if (!embedded(body, header, field, record, issue) ||
                        !descriptor(body, record, *field.element, issue)) {
                        return false;
                    }
                } else if (&field == &directory) {
                    const auto &variant = *field.wire_element;
                    if (!auxiliary::variant_body(body,
                            header,
                            field.offset,
                            field.stride,
                            variant.record->wire.size,
                            variant.wire,
                            field.rva,
                            [&](Context &reader, View value, diagnostics::Failure &diagnostic) {
                        const auto *selected = streaming_directory_layout(field, value.size, diagnostic);
                        return selected &&
                            metadata(reader, value, *selected, !names_only || synthetic_token, diagnostic);
                    },
                            issue)) {
                        return false;
                    }
                } else if ((&field != &synthetic || !names_only || synthetic_token) &&
                    !read_feature_step(body, header, layout, step, issue)) {
                    return false;
                }
            }
            return true;
        }, failure);
    }

    const FeatureRecord *streaming_directory_layout(
        const FeatureField &field, std::size_t size, diagnostics::Failure &failure) {
        if (size == field.stride) {
            return field.element;
        }
        if (size == field.wire_element->record->wire.size) {
            return field.wire_element->record;
        }
        failure = {"unsupported_layout", localization::message("message.streaming.metadata_layout_is_not_supported")};
        return nullptr;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
