#include "zone.hpp"
#include "field_arrays.hpp"
#include "vm_arrays.hpp"
#include "../../model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using field_arrays::Count;
        using field_arrays::field_array;
        template<class Count = std::uint32_t>
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {},
            std::size_t alignment = 1,
            bool wrap_byte_extent = false,
            std::uint32_t signed_count_add = 0,
            std::uint64_t count_mask = UINT64_MAX) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, slot, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            Count read_2;
            if (!c.field<Count>(v, at, read_2, operation_failure, rva)) {
                return false;
            }
            auto n = (static_cast<std::size_t>(read_2) + signed_count_add) & count_mask;
            if (wrap_byte_extent) {
                n *= stride;
                stride = 1;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(
                c, v, slot, n, stride, gate, rva, child, false, validation, operation_failure, alignment);
        }
        bool script(Context &c, View v, const FeatureField &field, diagnostics::Failure &failure) {
            std::uint32_t low;
            if (!c.field(v, field.offset, low, failure, field.rva)) {
                return false;
            }
            const auto source_offset = c.cursor;
            std::uint32_t high;
            if (!c.physical(high, failure, 0x24da830, field.offset)) {
                return false;
            }
            if (field.retain_script_source) {
                c.edit(c.data.script_string_sources, {v.allocation, v.offset + field.offset}) =
                    (std::uint64_t(high) << 32) | low;
            }
            if (field.retain_script_location && c.data.native) {
                c.edit(c.data.map_script_fields, {v.allocation, v.offset + field.offset}) = {low, high, source_offset};
            }
            return true;
        }
        bool buffer_descriptor(Context &c,
            View view,
            bool require_extent,
            diagnostics::Failure &failure,
            const FeatureRecord *inline_element = nullptr);
        bool read_selector(
            Context &, View, std::size_t, std::size_t, std::uint32_t, std::uint64_t &, diagnostics::Failure &);
        bool select_condition(
            Context &, View, const FeatureField::Condition &, std::uint32_t, bool &, diagnostics::Failure &);

        bool calculate_count(Context &c,
            View view,
            const FeatureField &field,
            std::optional<View> parent,
            std::uint64_t &count,
            diagnostics::Failure &failure) {
            count = field.sum_count_terms ? 0 : 1;
            for (const auto &term : field.count_terms) {
                std::uint64_t factor;
                if (term.literal) {
                    factor = *term.literal;
                } else {
                    if (term.parent && !parent) {
                        failure = c.failure(field.rva, field.offset, "invalid_input", "Missing FF25 count parent");
                        return false;
                    }
                    if (!read_selector(
                            c, term.parent ? *parent : view, term.offset, term.width, field.rva, factor, failure)) {
                        return false;
                    }
                    if (term.range_end) {
                        std::uint64_t end;
                        if (!read_selector(c, view, *term.range_end, term.width, field.rva, end, failure)) {
                            return false;
                        }
                        factor = end - factor;
                    }
                }
                if (factor > (UINT64_MAX - term.add) / term.scale) {
                    failure = c.failure(field.rva,
                        field.offset,
                        "invalid_input",
                        localization::message("message.context.serialized_array_size_overflow"));
                    return false;
                }
                factor = (factor * term.scale + term.add) & term.mask;
                if (field.sum_count_terms) {
                    if (!field.wrap_count_product && factor > field.count_limit - count) {
                        failure = c.failure(field.rva,
                            field.offset,
                            "invalid_input",
                            localization::message("message.context.serialized_array_size_overflow"));
                        return false;
                    }
                    count += factor;
                    continue;
                }
                if (!field.wrap_count_product && factor && count > field.count_limit / factor) {
                    failure = c.failure(field.rva,
                        field.offset,
                        "invalid_input",
                        localization::message("message.mayhem.mayhem_buffer_count_overflows_u32"));
                    return false;
                }
                count *= factor;
            }
            count = (count + field.count_bias) & field.count_limit;
            if (field.signed_count && count > field.count_limit / 2) {
                failure = c.failure(field.rva,
                    field.offset,
                    "invalid_input",
                    localization::message("message.field-arrays.negative_world_array_count"));
                return false;
            }
            auto divisor = field.count_divisor;
            if (const auto &rule = field.conditional_divisor) {
                if (rule->parent && !parent) {
                    failure = c.failure(field.rva, field.offset, "invalid_input", "Missing FF25 count divisor parent");
                    return false;
                }
                bool matched;
                if (!select_condition(c, rule->parent ? *parent : view, rule->condition, field.rva, matched, failure)) {
                    return false;
                }
                if (matched) {
                    divisor = rule->divisor;
                }
            }
            count /= divisor;
            if (count > (UINT64_MAX - field.count_post_bias) / field.count_post_scale) {
                failure = c.failure(field.rva,
                    field.offset,
                    "invalid_input",
                    localization::message("message.context.serialized_array_size_overflow"));
                return false;
            }
            count = count * field.count_post_scale + field.count_post_bias;
            return true;
        }

        /// @brief 先建立绑定，再读取与绑定同序的表计数及子体。
        bool bound_array(Context &c,
            View view,
            const FeatureField &field,
            std::size_t stride,
            std::optional<View> parent,
            const Child &child,
            diagnostics::Failure &failure) {
            std::uint64_t count = 0;
            if (field.eager_count &&
                !read_selector(c, view, field.count_offset, field.count_width, field.rva, count, failure)) {
                return false;
            }
            std::uint64_t token;
            if (!c.field(view, field.offset, token, failure, field.rva)) {
                return false;
            }
            if (!token) {
                return true;
            }
            Reference reference;
            if (!c.reference_slot(view, field.offset, field.rva, token, failure) ||
                !c.begin_reference(token,
                    field.alignment,
                    field.gated,
                    reference,
                    failure,
                    field.gated,
                    field.value_rows ? ReferenceEffects::value : ReferenceEffects::nested)) {
                return false;
            }
            if (field.gated && !reference.inline_data) {
                return true;
            }

            if (field.bound_count) {
                const auto &source = *field.bound_count;
                View rows;
                if (!auxiliary::untyped_target(c, view, source.slot, field.rva, rows, failure) ||
                    !read_selector(c, rows, source.offset, source.width, field.rva, count, failure)) {
                    return false;
                }
            } else if (field.image_count) {
                AssetHeader image;
                if (!c.asset_header(view, field.image_count->slot, 14, field.rva, image, failure)) {
                    return false;
                }
                if (!image.layouts || image.bytes.empty()) {
                    failure = {"input_missing",
                        localization::message(
                            "message.vector-field.vector_field_image_header_is_unavailable_at_its_loader_event")};
                    return false;
                }
                const auto &fields = image.layouts->image.root.fields;
                const auto selected = fields.find(field.image_count->field);
                if (selected == fields.end() || selected->second.padding ||
                    !std::has_single_bit(selected->second.width) || selected->second.width > sizeof(std::uint64_t) ||
                    selected->second.offset + selected->second.width > image.bytes.size()) {
                    failure = {"unsupported_layout", "FF25 bound image count field has no compatible source extent"};
                    return false;
                }
                count = iw_fastfile::data_word(image.bytes.subspan(selected->second.offset, selected->second.width));
            } else if (field.fixed_count) {
                count = *field.fixed_count;
            } else if (!field.count_terms.empty()) {
                if (!calculate_count(c, view, field, parent, count, failure)) {
                    return false;
                }
            } else if (!field.eager_count) {
                if (!read_selector(c, view, field.count_offset, field.count_width, field.rva, count, failure)) {
                    return false;
                }
                if (field.signed_count && (count & (std::uint64_t{1} << (field.count_width * 8 - 1)))) {
                    failure = c.failure(field.rva,
                        field.count_offset,
                        "invalid_input",
                        localization::message(field.signed_count_message.empty()
                                ? "message.provider-tail.negative_signed_animation_table_count"
                                : field.signed_count_message));
                    return false;
                }
            }
            const auto row_rva = field.row_rva ? field.row_rva : field.rva;
            std::size_t size;
            if (field.wrap_byte_extent) {
                size = count * stride;
            } else if (!c.checked_size(count, stride, size, failure, row_rva, field.count_offset)) {
                return false;
            }
            c.observe_field(view,
                field.offset,
                {.kind = ObservedField::Kind::array,
                    .width = sizeof(token),
                    .count = count,
                    .stride = stride,
                    .reader = field.rva});
            if (field.count_width) {
                c.set_array_count_source(view, field.offset, field.count_offset, field.count_width, field.alignment);
            }
            if (!field.count_expression.empty()) {
                c.describe_field(view, field.offset, field.name, field.count_expression);
            }

            std::pair<View, bool> data;
            View rows;
            if (!c.read(size, data, failure) || !c.bind_reference(reference, data.first, rows, failure)) {
                return false;
            }
            if (data.second && child) {
                for (std::size_t index = 0; index < count; ++index) {
                    View row;
                    if (index > SIZE_MAX / stride) {
                        failure = c.failure(row_rva,
                            0,
                            "invalid_input",
                            localization::message("message.misc-inputs.row_offset_overflow"));
                        return false;
                    }
                    if (!c.check(failure) || !c.subview(rows, index * stride, stride, row, failure, row_rva) ||
                        !child(c, row, failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(reference, failure);
        }

        /// @brief 先确定计数和盘面范围，再按 native 槽语义打开绑定。
        bool early_array(Context &c,
            View view,
            const FeatureField &field,
            std::uint32_t rva,
            std::size_t stride,
            std::optional<View> parent,
            const FeatureRecord *&element,
            const Child &child,
            diagnostics::Failure &failure) {
            std::uint64_t token = 0;
            const bool inspect_slot =
                field.count_requires_slot || (field.wire_element && field.wire_element->require_slot);
            if (inspect_slot && !c.field(view, field.offset, token, failure, rva)) {
                return false;
            }
            if (field.count_requires_slot && !token) {
                return true;
            }
            std::uint64_t count;
            if (field.fixed_count) {
                count = *field.fixed_count;
            } else if (!field.count_terms.empty()) {
                if (!calculate_count(c, view, field, parent, count, failure)) {
                    return false;
                }
            } else {
                if (!field.eager_count) {
                    std::uint64_t token;
                    if (!c.field(view, field.offset, token, failure, rva)) {
                        return false;
                    }
                    if (!token) {
                        return true;
                    }
                }
                if (!read_selector(c, view, field.count_offset, field.count_width, rva, count, failure)) {
                    return false;
                }
                if (field.signed_count && (count & (std::uint64_t{1} << (8 * field.count_width - 1)))) {
                    failure = c.failure(rva,
                        field.count_offset,
                        "invalid_input",
                        localization::message(field.signed_count_message.empty()
                                ? "message.particles.negative_signed_array_count"
                                : field.signed_count_message));
                    return false;
                }
                if (field.count_add) {
                    std::uint64_t addend;
                    if (!read_selector(c, view, *field.count_add, field.count_width, rva, addend, failure)) {
                        return false;
                    }
                    count += addend;
                }
                if (field.count_condition) {
                    bool use_count;
                    if (!select_condition(c, view, *field.count_condition, rva, use_count, failure)) {
                        return false;
                    }
                    if (!use_count) {
                        count = 0;
                    }
                }
                if (field.count_when_different) {
                    std::uint64_t other;
                    if (!read_selector(c, view, *field.count_when_different, field.count_width, rva, other, failure)) {
                        return false;
                    }
                    if (count == other) {
                        count = 0;
                    }
                }
            }
            if (field.wire_element) {
                const auto &wire = *field.wire_element;
                const bool preferred =
                    wire.preferred_wire && c.wire_layout_choices.test(static_cast<std::size_t>(*wire.preferred_wire));
                if (preferred || (count && (!wire.require_slot || token) && c.alternative(wire.wire))) {
                    element = wire.record;
                    stride = element->wire.size;
                }
            }
            if (!field.count_overflow_message.empty() && count > SIZE_MAX / stride) {
                failure =
                    c.failure(rva, field.offset, "count-overflow", localization::message(field.count_overflow_message));
                return false;
            }
            std::optional<View> target;
            const auto loaded = field.defer_extent_check
                ? vm::ref_array(c, view, field.offset, count, stride, field.gated, rva, failure, child, true)
                : reference_array(c,
                      view,
                      field.offset,
                      count,
                      stride,
                      field.gated,
                      rva,
                      child,
                      true,
                      target,
                      failure,
                      field.alignment,
                      field.value_rows);
            if (!loaded) {
                return false;
            }
            if (field.fixed_count) {
                return true;
            }
            if (field.count_expression.empty()) {
                c.set_array_count_source(view, field.offset, field.count_offset, field.count_width, field.alignment);
            } else {
                c.describe_field(view, field.offset, field.name, field.count_expression);
            }
            return true;
        }

        /// @brief 执行已声明的数组物化方式，保留本地槽判定与读取计数的先后关系。
        bool configured_array(Context &c,
            View view,
            const FeatureField &field,
            std::uint32_t enclosing_rva,
            std::size_t stride,
            std::optional<View> parent,
            const FeatureRecord *&element,
            const Child &child,
            diagnostics::Failure &failure) {
            if (field.extent_after_reference) {
                return bound_array(c, view, field, stride, parent, child, failure);
            }
            if (field.extent_before_reference) {
                return early_array(
                    c, view, field, field.rva ? field.rva : enclosing_rva, stride, parent, element, child, failure);
            }
            if (field.wire_element) {
                const auto &alternate = *field.wire_element;
                if (alternate.use_bound_extent) {
                    return auxiliary::variant_body(c,
                        view,
                        field.offset,
                        field.stride,
                        alternate.record->wire.size,
                        alternate.wire,
                        field.rva,
                        [&](Context &body, View row, diagnostics::Failure &issue) {
                        if (row.size == alternate.record->wire.size) {
                            element = alternate.record;
                        } else if (row.size != field.stride) {
                            issue = {"unsupported_layout", "FF25 bound reference has an undeclared body extent"};
                            return false;
                        }
                        return child(body, row, issue);
                    },
                        failure);
                }
                if (alternate.before_binding) {
                    bool probe = true;
                    if (!field.fixed_count) {
                        std::uint64_t token;
                        std::int32_t count;
                        if (!c.field(view, field.offset, token, failure, field.rva) ||
                            !c.field(view, field.count_offset, count, failure, field.rva)) {
                            return false;
                        }
                        probe = token && count > 0;
                    }
                    if (probe && c.alternative(alternate.wire)) {
                        element = alternate.record;
                    }
                }
                const auto loaded = auxiliary::deferred_array(c,
                    view,
                    field.offset,
                    field.gated,
                    field.rva,
                    [&](Context &body, auxiliary::ExtentValue &extent, diagnostics::Failure &issue) {
                    std::size_t count;
                    if (field.fixed_count) {
                        count = *field.fixed_count;
                    } else if (field.signed_count) {
                        const auto count_field = Count::I32(field.count_offset);
                        if (!count_field.read(body, view, field.rva, count, issue)) {
                            return false;
                        }
                    } else {
                        std::uint64_t source_count;
                        if (!read_selector(
                                body, view, field.count_offset, field.count_width, field.rva, source_count, issue)) {
                            return false;
                        }
                        count = source_count;
                    }
                    if ((count || alternate.probe_zero_count) && !alternate.before_binding &&
                        body.alternative(alternate.wire)) {
                        element = alternate.record;
                    }
                    extent = {count, element->wire.size};
                    return true;
                },
                    child,
                    failure,
                    field.value_rows);
                if (loaded && !field.fixed_count) {
                    c.observe_field(view,
                        field.count_offset,
                        {.kind = field.signed_count ? ObservedField::Kind::signed_integer
                                                    : ObservedField::Kind::unsigned_integer,
                            .width = field.count_width,
                            .reader = field.rva});
                    c.set_array_count_source(
                        view, field.offset, field.count_offset, field.count_width, field.alignment);
                }
                return loaded;
            }
            if (!field.count_terms.empty()) {
                if (field.count_requires_slot) {
                    std::uint64_t token;
                    if (!c.field(view, field.offset, token, failure, field.rva)) {
                        return false;
                    }
                    if (!token) {
                        return true;
                    }
                }
                std::uint64_t count;
                if (!calculate_count(c, view, field, parent, count, failure) ||
                    !field_array(c,
                        view,
                        field.offset,
                        Count::Fixed(count),
                        stride,
                        field.gated,
                        field.rva,
                        failure,
                        child,
                        field.alignment,
                        field.value_rows)) {
                    return false;
                }
                c.describe_field(view, field.offset, field.name, field.count_expression);
                return true;
            }
            if (field.deferred_count || field.eager_count) {
                const auto count = [&]() {
                    if (field.fixed_count) {
                        return Count::Fixed(*field.fixed_count);
                    }
                    switch (field.count_width) {
                    case 1:
                        return Count::U8(field.count_offset);
                    case 2:
                        return field.sign_extend_count ? Count::I16Extent(field.count_offset)
                                                       : Count::U16(field.count_offset);
                    case 4:
                        return field.signed_count
                            ? Count::I32(field.count_offset, field.sign_extend_count, field.signed_count_add)
                            : Count::U32(field.count_offset);
                    default:
                        return Count::U64(field.count_offset);
                    }
                }();
                if (field.deferred_count) {
                    if (field.count_condition) {
                        const auto loaded = auxiliary::deferred_array(c,
                            view,
                            field.offset,
                            field.gated,
                            field.rva,
                            [&](Context &body, auxiliary::ExtentValue &extent, diagnostics::Failure &issue) {
                            bool enabled;
                            std::size_t rows = 0;
                            if (!select_condition(body, view, *field.count_condition, field.rva, enabled, issue) ||
                                (enabled && !count.read(body, view, field.rva, rows, issue))) {
                                return false;
                            }
                            extent = {rows, field.stride};
                            return true;
                        },
                            child,
                            failure,
                            field.value_rows);
                        if (loaded) {
                            c.describe_field(view, field.offset, field.name, field.count_expression);
                        }
                        return loaded;
                    }
                    return field_array(c,
                        view,
                        field.offset,
                        count,
                        field.stride,
                        field.gated,
                        field.rva,
                        failure,
                        child,
                        field.alignment,
                        field.value_rows);
                }
                std::size_t extent = 0;
                bool use_count = true;
                if (field.count_condition &&
                    !select_condition(c, view, *field.count_condition, field.rva, use_count, failure)) {
                    return false;
                }
                std::optional<View> bound;
                if ((use_count && !count.read(c, view, field.rva, extent, failure)) ||
                    !reference_array(c,
                        view,
                        field.offset,
                        extent,
                        field.stride,
                        field.gated,
                        field.rva,
                        child,
                        false,
                        bound,
                        failure,
                        field.alignment,
                        field.value_rows)) {
                    return false;
                }
                if (field.count_condition) {
                    c.describe_field(view, field.offset, field.name, field.count_expression);
                } else {
                    c.set_array_count_source(
                        view, field.offset, field.count_offset, field.count_width, field.alignment);
                }
                return true;
            }
            if (field.fixed_count) {
                std::optional<View> loaded;
                return reference_array(c,
                    view,
                    field.offset,
                    *field.fixed_count,
                    field.stride,
                    field.gated,
                    field.rva,
                    child,
                    false,
                    loaded,
                    failure,
                    field.alignment);
            }
            const auto consume = [&]<class Unsigned>() {
                const auto array = [&]<class CountType>() {
                    return counted<CountType>(c,
                        view,
                        field.offset,
                        field.count_offset,
                        field.stride,
                        field.gated,
                        field.rva,
                        failure,
                        child,
                        field.alignment,
                        field.wrap_byte_extent,
                        field.signed_count_add,
                        field.count_mask);
                };
                return field.signed_count ? array.template operator()<std::make_signed_t<Unsigned>>()
                                          : array.template operator()<Unsigned>();
            };
            const auto loaded = field.count_width == 1 ? consume.template operator()<std::uint8_t>()
                : field.count_width == 2               ? consume.template operator()<std::uint16_t>()
                : field.count_width == 4               ? consume.template operator()<std::uint32_t>()
                                                       : consume.template operator()<std::uint64_t>();
            if (loaded && !field.wrap_byte_extent) {
                c.set_array_count_source(view, field.offset, field.count_offset, field.count_width, field.alignment);
            }
            return loaded;
        }

        /// @brief 按声明复访问内嵌记录的引用槽，保留原生引用重访诊断。
        bool repeat_assets(Context &c, View view, const FeatureField &selector, diagnostics::Failure &failure) {
            std::uint8_t value;
            if (!c.field(view, selector.offset, value, failure, selector.rva)) {
                return false;
            }
            if (value != selector.repeat_value) {
                return true;
            }
            View scope;
            if (!c.subview(view, selector.repeated_offset, selector.element->wire.size, scope, failure, selector.rva)) {
                return false;
            }
            for (const auto *slot : selector.repeated_assets) {
                if (!c.asset_pointer(scope, slot->offset, slot->kind, slot->rva, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool read_selector(Context &c,
            View view,
            std::size_t offset,
            std::size_t width,
            std::uint32_t rva,
            std::uint64_t &selector,
            diagnostics::Failure &failure) {
            const auto read = [&]<class Value>() {
                Value value;
                if (!c.field(view, offset, value, failure, rva)) {
                    return false;
                }
                selector = value;
                return true;
            };
            switch (width) {
            case 1:
                return read.template operator()<std::uint8_t>();
            case 2:
                return read.template operator()<std::uint16_t>();
            case 4:
                return read.template operator()<std::uint32_t>();
            default:
                return read.template operator()<std::uint64_t>();
            }
        }

        bool select_condition(Context &c,
            View view,
            const FeatureField::Condition &condition,
            std::uint32_t rva,
            bool &matches,
            diagnostics::Failure &failure) {
            std::uint64_t selector;
            if (!read_selector(c, view, condition.offset, condition.width, rva, selector, failure)) {
                return false;
            }
            matches = (std::ranges::find(condition.values, selector & condition.mask) != condition.values.end()) !=
                condition.invert;
            return true;
        }

        /// @brief 使用已核验的名称池状态判定可复用的同宽盘面子体。
        bool name_pool_layout(Context &c,
            View view,
            std::optional<View> parent,
            const FeatureRecord::WireChoice &choice,
            bool &present,
            bool &verified,
            diagnostics::Failure &failure) {
            const auto &plan = *choice.name_pool_evidence;
            std::uint64_t earlier, fallback, candidate;
            if (!c.field(view, plan.earlier, earlier, failure, choice.rva) ||
                !c.field(view, plan.fallback, fallback, failure, plan.fallback_rva) ||
                !c.field(view, plan.candidate, candidate, failure, choice.rva)) {
                return false;
            }
            present = earlier || fallback || candidate;
            constexpr auto serialized_payload = (1ull << 63) | (1ull << 60);
            const auto fallback_key = fallback & token_mask;
            const auto candidate_key = candidate & token_mask;
            std::uint64_t evidence_key = 0;
            std::size_t evidence_offset = 0;
            if (fallback_key && !(fallback & serialized_payload) && !c.data.name_pool.contains(fallback_key)) {
                evidence_key = fallback_key;
                evidence_offset = plan.fallback;
            } else if (!earlier && !fallback && candidate_key && !(candidate & serialized_payload)) {
                const auto pooled = c.data.name_pool.find(candidate_key);
                if (pooled != c.data.name_pool.end() && pooled->second.size == plan.pool_record->wire.size) {
                    evidence_key = candidate_key;
                    evidence_offset = plan.candidate;
                }
            }
            if (evidence_key) {
                if (parent && parent->allocation == view.allocation && parent->offset <= view.offset) {
                    evidence_offset += view.offset - parent->offset;
                }
                diagnostics::Failure visibility;
                verified = c.require_state("name_pool", evidence_key, visibility, evidence_offset);
                if (!verified && visibility.code != "dependency_unresolved") {
                    failure = std::move(visibility);
                    return false;
                }
            }
            return true;
        }

        /// @brief 按布局的 read_order 消费记录并暴露同一份已绑定字段。
        bool configured_feature(Context &c,
            View view,
            const FeatureRecord &record,
            diagnostics::Failure &failure,
            std::uint32_t enclosing_rva = 0,
            std::optional<View> parent = {},
            std::size_t first_step = 0,
            std::optional<std::size_t> end_step = {},
            bool recursion_entered = false) {
            if (record.recursion_rva && !recursion_entered) {
                return c.with_recursion(*record.recursion_rva, [&](Context &body, diagnostics::Failure &issue) {
                    return configured_feature(
                        body, view, record, issue, enclosing_rva, parent, first_step, end_step, true);
                }, failure);
            }
            if (record.wire_choice) {
                const auto &choice = *record.wire_choice;
                bool match = false;
                bool verified_pool = false;
                if (choice.name_pool_evidence &&
                    !name_pool_layout(c, view, parent, choice, match, verified_pool, failure)) {
                    return false;
                }
                for (const auto &group : choice.any_present) {
                    bool all_present = true;
                    for (const auto [offset, width] : group) {
                        std::uint64_t value;
                        if (!read_selector(c, view, offset, width, choice.rva, value, failure)) {
                            return false;
                        }
                        all_present &= value != 0;
                    }
                    match |= all_present;
                }
                for (const auto &rule : choice.any_different) {
                    std::uint64_t key, first, second;
                    if (!c.field(view, rule.slot, key, failure, choice.rva) ||
                        !read_selector(c, view, rule.first, rule.width, choice.rva, first, failure) ||
                        !read_selector(c, view, rule.second, rule.width, rule.second_rva, second, failure)) {
                        return false;
                    }
                    match |= key && first != second;
                }
                for (const auto &rule : choice.any_positive) {
                    std::uint64_t key, value;
                    if (!c.field(view, rule.slot, key, failure, choice.rva) ||
                        !read_selector(c, view, rule.value, rule.width, choice.rva, value, failure)) {
                        return false;
                    }
                    match |= key && value && !(value & (std::uint64_t{1} << (8 * rule.width - 1)));
                }
                const bool preferred = choice.preferred_wire &&
                    c.wire_layout_choices.test(static_cast<std::size_t>(*choice.preferred_wire));
                if (verified_pool || preferred ||
                    (match &&
                        (c.alternative(choice.wire) ||
                            (choice.alternate_wire && c.alternative(*choice.alternate_wire))))) {
                    c.edit(c.data.configured_record_variants, view) = true;
                    return configured_feature(
                        c, view, *choice.record, failure, enclosing_rva, parent, first_step, end_step);
                }
            }
            c.observe_layout(view, record.wire.words);
            const auto *request = c.source_request_fields && record.source_request ? &*record.source_request : nullptr;
            const auto last = request ? request->last + 1 : record.fields.size();
            const auto end = std::min(last, end_step.value_or(last));
            for (std::size_t step = first_step; step < end; ++step) {
                const auto &field = record.fields[step];
                if (request && request->guard_before == step) {
                    bool stop;
                    if (!select_condition(c, view, request->stop_when, request->guard_rva, stop, failure)) {
                        return false;
                    }
                    if (stop) {
                        return true;
                    }
                }
                if (field.condition) {
                    bool matches;
                    if (!select_condition(c, view, *field.condition, field.rva, matches, failure)) {
                        return false;
                    }
                    if (!matches) {
                        continue;
                    }
                }
                switch (field.action) {
                case FeatureAction::asset: {
                    auto kind = field.kind;
                    auto rva = field.rva;
                    if (!field.asset_variants.empty()) {
                        std::uint64_t selector;
                        if (!read_selector(
                                c, view, field.selector_offset, field.selector_width, rva, selector, failure)) {
                            return false;
                        }
                        const auto branch = field.asset_variants.find(selector);
                        if (branch == field.asset_variants.end()) {
                            break;
                        }
                        kind = branch->second.kind;
                        rva = branch->second.rva;
                    }
                    if (!c.asset_pointer(view, field.offset, kind, rva, failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::cstring:
                    if (!string_field(c, view, field.offset, field.rva, failure)) {
                        return false;
                    }
                    break;
                case FeatureAction::script_string:
                    if (!script(c, view, field, failure)) {
                        return false;
                    }
                    break;
                case FeatureAction::script_string_physical: {
                    std::uint32_t value;
                    if (!c.physical(
                            value, failure, field.rva, field.transport_diagnostic_offset.value_or(field.offset))) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::name_pool_register: {
                    const auto &rule = *field.name_registration;
                    View target;
                    if (!c.subview(view, field.offset, rule.record_size, target, failure, field.rva) ||
                        !c.with_stream(*field.stream, [&](Context &body, diagnostics::Failure &issue) {
                        std::pair<View, bool> serialized;
                        std::uint64_t key;
                        if (!body.read(rule.key_size, serialized, issue) ||
                            !body.field(serialized.first, rule.key_offset, key, issue, field.rva)) {
                            return false;
                        }
                        if (!(key & rule.skip_mask) && !body.data.name_pool.contains(key & token_mask)) {
                            body.edit(body.data.name_pool, key & token_mask) = target;
                        }
                        return true;
                    }, failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::name_pool_lookup: {
                    std::uint64_t token;
                    if (!c.field(view, field.offset, token, failure, field.rva)) {
                        return false;
                    }
                    if (!token) {
                        break;
                    }
                    const auto key = token & token_mask;
                    if (!c.require_state("name_pool", key, failure, field.offset)) {
                        return false;
                    }
                    if (const auto found = c.data.name_pool.find(key); found != c.data.name_pool.end()) {
                        ByteSpan verified;
                        if (!c.bytes(found->second, verified, failure)) {
                            return false;
                        }
                        c.edit(c.data.bindings, {view.allocation, view.offset + field.offset}) = {found->second};
                        c.edit(c.data.binding_dependencies, {view.allocation, view.offset + field.offset}) =
                            std::format("name_pool:0x{:016x}", key);
                    }
                    break;
                }
                case FeatureAction::array: {
                    Child child;
                    const auto *element = field.element;
                    if (field.alternative_element) {
                        const auto &alternative = *field.alternative_element;
                        bool matches;
                        if (!select_condition(c, view, alternative.when, field.rva, matches, failure)) {
                            return false;
                        }
                        if (matches) {
                            element = alternative.record;
                        }
                    }
                    if (element && (!field.value_rows || c.capture_fields)) {
                        const auto scope = field.keep_count_scope ? parent : std::optional{view};
                        child = [&element, scope](Context &body, View row, diagnostics::Failure &issue) {
                            return configured_feature(body, row, *element, issue, 0, scope);
                        };
                    } else if (field.buffer_element) {
                        child = [&field](Context &body, View row, diagnostics::Failure &issue) {
                            return buffer_descriptor(body, row, false, issue, field.buffer_inline_element);
                        };
                    }
                    const auto stride = element ? element->wire.size : field.stride;
                    const auto consume = [&](Context &body, diagnostics::Failure &issue) {
                        if (!field.recurse) {
                            return configured_array(
                                body, view, field, enclosing_rva, stride, parent, element, child, issue);
                        }
                        std::uint64_t token;
                        if (!body.field(view, field.offset, token, issue, field.rva)) {
                            return false;
                        }
                        return !token ||
                            body.with_recursion(field.rva, [&](Context &nested, diagnostics::Failure &error) {
                            return configured_array(
                                nested, view, field, enclosing_rva, stride, parent, element, child, error);
                        }, issue);
                    };
                    const auto loaded =
                        field.stream ? c.with_stream(*field.stream, consume, failure) : consume(c, failure);
                    if (!loaded) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::tagged_data:
                    if (!read_feature_data_field(c, view, field.offset, field.rva, failure, field.name)) {
                        return false;
                    }
                    break;
                case FeatureAction::tagged_properties: {
                    View value;
                    const auto &layout = c.input.model_layouts->features.data.array;
                    if (!c.subview(view, field.offset, layout.size, value, failure, field.rva)) {
                        return false;
                    }
                    c.observe_embedded(view, value, field.name);
                    if (!read_feature_property_array(c, value, failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::stream_buffer:
                    if (!read_buffer_at(c,
                            view,
                            field.offset,
                            field.count_offset,
                            field.flags_offset,
                            field.inline_mask,
                            failure)) {
                        return false;
                    }
                    break;
                case FeatureAction::inline_array: {
                    View table;
                    const auto count = *field.fixed_count;
                    const auto size = count * field.stride;
                    if (!c.subview(view, field.offset, size, table, failure, field.rva)) {
                        return false;
                    }
                    c.observe_embedded(view, table, field.name, field.stride, record.wire.words);
                    for (std::size_t index = 0; index < count; ++index) {
                        View row;
                        if (!c.check(failure) ||
                            !c.subview(table, index * field.stride, field.stride, row, failure, field.rva)) {
                            return false;
                        }
                        if (field.owner_asset_slots) {
                            c.observe_layout(row, field.element->wire.words);
                            const auto row_offset = field.offset + index * field.stride;
                            for (const auto &slot : field.element->fields) {
                                if (!c.asset_pointer(view, row_offset + slot.offset, slot.kind, slot.rva, failure)) {
                                    return false;
                                }
                            }
                        } else if (!configured_feature(c, row, *field.element, failure)) {
                            return false;
                        }
                    }
                    break;
                }
                case FeatureAction::variant: {
                    std::uint64_t selector;
                    if (!read_selector(
                            c, view, field.selector_offset, field.selector_width, field.rva, selector, failure)) {
                        return false;
                    }
                    const auto branch = field.variants.find(selector & field.selector_mask);
                    if (branch == field.variants.end()) {
                        break;
                    }
                    View payload, child;
                    if (!c.subview(view, field.offset, field.variant_width, payload, failure, field.rva) ||
                        !c.subview(payload, 0, branch->second->wire.size, child, failure, field.rva)) {
                        return false;
                    }
                    c.observe_embedded(view, payload, field.name);
                    c.observe_embedded(payload, child, "selected");
                    if (!configured_feature(c, child, *branch->second, failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::wire_reference: {
                    std::uint64_t selector = 0;
                    if (field.selector_from_parent && !parent) {
                        failure = c.failure(
                            field.rva, field.offset, "invalid_input", "Missing FF25 parent reference selector");
                        return false;
                    }
                    const auto selector_view = field.selector_from_parent ? *parent : view;
                    if (field.selector_width &&
                        !read_selector(c,
                            selector_view,
                            field.selector_offset,
                            field.selector_width,
                            field.rva,
                            selector,
                            failure)) {
                        return false;
                    }
                    if (field.probe_reference_slot) {
                        std::uint64_t token;
                        if (!c.field(view, field.offset, token, failure, field.rva)) {
                            return false;
                        }
                        if (!token) {
                            break;
                        }
                    }
                    const auto branch_index = field.wire_references.find(selector);
                    if (branch_index == field.wire_references.end() ||
                        (branch_index->second.absent_changelist &&
                            branch_index->second.absent_changelist == c.input.source_changelist)) {
                        const auto &unknown = field.unknown_reference;
                        if (unknown && selector <= unknown->through &&
                            std::ranges::find(unknown->except, selector) == unknown->except.end()) {
                            const auto message = unknown->format_selector_hex
                                ? localization::message(field.unsupported_message,
                                      {std::format("0x{:0{}x}", selector, field.selector_width * 2)})
                                : localization::message(field.unsupported_message);
                            failure = c.failure(unknown->rva ? unknown->rva : field.rva,
                                unknown->at_selector_field ? field.selector_offset : selector,
                                field.unsupported_code.c_str(),
                                message);
                            return false;
                        }
                        break;
                    }
                    const auto &branch = branch_index->second;
                    if (branch.probe_slot_rva) {
                        std::uint64_t token;
                        if (!c.field(view, field.offset, token, failure, branch.probe_slot_rva)) {
                            return false;
                        }
                        if (!token) {
                            break;
                        }
                    }
                    const auto select = [&](Context &source) -> const FeatureField::WireReference::Choice * {
                        const auto found = std::ranges::find_if(branch.choices, [&](const auto &choice) {
                            return (!choice.changelist || choice.changelist == source.input.source_changelist) &&
                                (!choice.root_kind || source.kind == *choice.root_kind) &&
                                std::ranges::all_of(choice.wires, [&](const auto wire) {
                                return source.alternative(wire);
                            });
                        });
                        return found != branch.choices.end() ? &*found : nullptr;
                    };
                    if (branch.select_after_binding) {
                        const FeatureRecord *layout = nullptr;
                        if (!auxiliary::deferred_visit(c,
                                view,
                                field.offset,
                                branch.gated,
                                branch.rva,
                                [&](Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                            const auto *choice = select(source);
                            layout = choice ? choice->record : branch.record;
                            extent = {1, layout->wire.size};
                            return true;
                        },
                                [&](Context &source,
                                    View value,
                                    std::size_t,
                                    std::size_t,
                                    diagnostics::Failure &issue) {
                            return configured_feature(source, value, *layout, issue, branch.rva, view);
                        },
                                failure)) {
                            return false;
                        }
                        break;
                    }
                    const auto *choice = select(c);
                    const auto *layout = choice ? choice->record : branch.record;
                    if (!layout) {
                        break;
                    }
                    if (!choice && branch.bound_variant) {
                        const auto [wire, alternate] = *branch.bound_variant;
                        if (!auxiliary::variant_body(c,
                                view,
                                field.offset,
                                layout->wire.size,
                                alternate->wire.size,
                                wire,
                                branch.rva,
                                [&](Context &source, View value, diagnostics::Failure &issue) {
                            const auto matches = [&](const FeatureRecord *candidate) {
                                return candidate && candidate->wire.size == value.size;
                            };
                            const auto existing = std::ranges::find_if(branch.choices, [&](const auto &item) {
                                return matches(item.record);
                            });
                            const auto *body = matches(layout)     ? layout
                                : matches(alternate)               ? alternate
                                : existing != branch.choices.end() ? existing->record
                                                                   : nullptr;
                            if (!body) {
                                issue = {"unsupported_layout", "FF25 bound reference has an undeclared body extent"};
                                return false;
                            }
                            return configured_feature(source, value, *body, issue, branch.rva, view);
                        },
                                failure)) {
                            return false;
                        }
                        break;
                    }
                    const auto rva = choice ? choice->rva.value_or(branch.rva) : branch.rva;
                    Child child;
                    if (field.visit_empty_reference || !layout->fields.empty()) {
                        child = [&](Context &source, View value, diagnostics::Failure &issue) {
                            return configured_feature(source, value, *layout, issue, rva, view);
                        };
                    }
                    std::optional<View> value;
                    if (!reference_array(c,
                            view,
                            field.offset,
                            1,
                            layout->wire.size,
                            branch.gated,
                            rva,
                            child,
                            branch.extent_before_reference,
                            value,
                            failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::reference_record: {
                    const auto *layout = field.element;
                    if (!layout) {
                        std::uint64_t selector;
                        if (!read_selector(
                                c, view, field.selector_offset, field.selector_width, field.rva, selector, failure)) {
                            return false;
                        }
                        const auto branch = field.variants.find(selector & field.selector_mask);
                        if (branch == field.variants.end()) {
                            break;
                        }
                        layout = branch->second;
                        if (!field.gated) {
                            Child child;
                            if (!layout->fields.empty()) {
                                child = [&](Context &body, View target, diagnostics::Failure &error) {
                                    return configured_feature(body, target, *layout, error, field.rva, view);
                                };
                            }
                            std::optional<View> payload;
                            if (!reference_array(c,
                                    view,
                                    field.offset,
                                    1,
                                    layout->wire.size,
                                    false,
                                    field.rva,
                                    child,
                                    false,
                                    payload,
                                    failure)) {
                                return false;
                            }
                            break;
                        }
                    }
                    c.observe_field(view,
                        field.offset,
                        {.kind = ObservedField::Kind::array,
                            .width = 8,
                            .count = 1,
                            .stride = layout->wire.size,
                            .reader = field.rva});
                    std::uint64_t key;
                    if (!c.field(view, field.offset, key, failure, field.rva)) {
                        return false;
                    }
                    if (!key) {
                        break;
                    }
                    Reference reference;
                    if (!c.reference_slot(view, field.offset, field.rva, key, failure) ||
                        !c.begin_reference(key, 1, true, reference, failure)) {
                        return false;
                    }
                    if (!reference.inline_data) {
                        break;
                    }
                    std::pair<View, bool> read;
                    if (!c.read(layout->wire.size, read, failure)) {
                        return false;
                    }
                    const auto [serialized, recurse] = read;
                    View target;
                    if (!c.bind_reference(reference, serialized, target, failure) ||
                        (recurse && !configured_feature(c, target, *layout, failure, field.rva, view)) ||
                        !c.finish_reference(reference, failure)) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::embedded:
                case FeatureAction::buffer: {
                    const auto size = field.action == FeatureAction::embedded
                        ? field.element->wire.size
                        : c.input.model_layouts->features.buffer.wire.size;
                    View child;
                    if (!c.subview(view, field.offset, size, child, failure, field.rva)) {
                        return false;
                    }
                    c.observe_embedded(view, child, field.name);
                    const auto scope = field.keep_count_scope ? parent : std::optional{view};
                    const bool loaded = field.action == FeatureAction::embedded
                        ? configured_feature(c, child, *field.element, failure, field.rva, scope)
                        : buffer_descriptor(
                              c, child, field.require_buffer_extent, failure, field.buffer_inline_element);
                    if (!loaded) {
                        return false;
                    }
                    break;
                }
                case FeatureAction::repeat_assets:
                    if (!repeat_assets(c, view, field, failure)) {
                        return false;
                    }
                    break;
                case FeatureAction::unsupported:
                    failure = c.failure(field.rva,
                        field.unsupported_offset.value_or(field.offset),
                        field.unsupported_code.c_str(),
                        localization::message(field.unsupported_message));
                    return false;
                }
            }
            if (!request && !end_step && record.transport_script_words) {
                const auto &words = *record.transport_script_words;
                for (std::size_t index = 0; index < words.count; ++index) {
                    std::uint32_t value;
                    if (!c.physical(value, failure, words.rva, 0)) {
                        return false;
                    }
                }
            }
            return true;
        }

        bool configured_feature_root(Context &c, const FeatureRoot &root, diagnostics::Failure &failure) {
            const auto *record = root.fallback;
            for (const auto &alternative : root.alternatives) {
                if (alternative.changelist && alternative.changelist != c.input.source_changelist) {
                    continue;
                }
                if (std::ranges::all_of(alternative.wires, [&](const auto wire) {
                    return c.alternative(wire);
                })) {
                    record = alternative.record;
                    break;
                }
            }
            std::pair<View, bool> read;
            const auto loaded = record->root_read_rva ? c.read(record->wire.size, read, failure, record->root_read_rva)
                                                      : c.read(record->wire.size, read, failure);
            if (!loaded) {
                return false;
            }
            const auto [view, recurse] = read;
            return !recurse ||
                c.with_stream(record->wire.child_stream, [&](Context &body, diagnostics::Failure &issue) {
                if (root.slot_choice && record == root.slot_choice->base) {
                    const auto &choice = *root.slot_choice;
                    bool present = false;
                    for (const auto [offset, width] : choice.slots) {
                        std::uint64_t token;
                        if (!read_selector(body, view, offset, width, choice.rva, token, issue)) {
                            return false;
                        }
                        present |= token != 0;
                    }
                    if (present && body.alternative(choice.wire)) {
                        if (!configured_feature(body, view, *choice.candidate, issue)) {
                            return false;
                        }
                        body.edit(body.data.configured_record_variants, view) = true;
                        return true;
                    }
                }
                if (!root.pool_choice || record != root.pool_choice->base) {
                    return configured_feature(body, view, *record, issue);
                }
                const auto &choice = *root.pool_choice;
                const auto &prefix = *choice.prefix;
                View prefix_view;
                if (!body.subview(view, prefix.offset, prefix.element->wire.size, prefix_view, issue, prefix.rva)) {
                    return false;
                }
                body.observe_embedded(view, prefix_view, prefix.name);
                if (!configured_feature(body, prefix_view, *prefix.element, issue, prefix.rva, view)) {
                    return false;
                }
                const auto has_verified_rows = [&](const FeatureField &groups, bool &bound) {
                    const auto &rows = *groups.element->child("rows");
                    std::uint64_t key;
                    std::uint8_t count;
                    if (!body.field(view, groups.offset + rows.offset, key, issue, choice.rva) ||
                        !body.field(view, groups.offset + rows.count_offset, count, issue, choice.rva)) {
                        return false;
                    }
                    const auto value = body.data.name_pool.find(key);
                    bound = key && !(key >> 60) && count && value != body.data.name_pool.end() &&
                        value->second.size == std::size_t(count) * rows.element->wire.size &&
                        body.data.verified_names.contains(key);
                    return true;
                };
                bool candidate, base;
                if (!has_verified_rows(*choice.candidate_groups, candidate) ||
                    !has_verified_rows(*choice.base_groups, base)) {
                    return false;
                }
                const auto selected = candidate != base ? candidate : body.alternative(choice.tie_break);
                if (selected) {
                    body.edit(body.data.configured_record_variants, view) = true;
                }
                return configured_feature(body, view, *(selected ? choice.candidate : record), issue, 0, {}, 1);
            }, failure);
        }
        /// @brief 消费内嵌 Ragdoll 描述的两组行，尺寸及读序来自当前源。
        bool ragdoll_descriptor(
            Context &c, View v, const iw_fastfile::RagdollLayout &layout, diagnostics::Failure &failure) {
            const auto &record = layout.descriptor;
            c.observe_layout(v, record.words);
            for (const auto step : record.read_order) {
                const auto field = iw_fastfile::ragdoll_descriptor_children[step];
                if (!counted(c,
                        v,
                        record.at(field),
                        record.count_at(field),
                        layout.descriptor_stride,
                        false,
                        0x1e99ac0,
                        failure)) {
                    return false;
                }
            }
            return true;
        }
        /// @brief 消费已预载的 GPU 描述符，保留已核验的数据流及后处理边界。
        bool buffer_descriptor(Context &c,
            View view,
            bool require_extent,
            diagnostics::Failure &failure,
            const FeatureRecord *inline_element) {
            const auto &layout = c.input.model_layouts->features.buffer;
            const auto &record = layout.wire;
            c.observe_layout(view, record.words);
            constexpr auto inline_reader = 0x1e2d0c0u;
            constexpr auto external_reader = 0x1ed8900u;
            std::uint32_t flags;
            if (!c.field(view, record.at("flags"), flags, failure, inline_reader)) {
                return false;
            }
            for (const auto step : record.read_order) {
                const auto field = feature_buffer_children[step];
                if (field == "inline_bytes") {
                    const auto mode = flags & layout.mode_mask;
                    if (std::ranges::find(layout.inline_modes, mode) == layout.inline_modes.end()) {
                        continue;
                    }
                    const auto extent = layout.inline_extent(flags);
                    std::optional<View> bytes;
                    if (!array(c, view, record.at(field), 1, extent, false, inline_reader, bytes, failure)) {
                        return false;
                    }
                    if (c.capture_fields && inline_element && bytes) {
                        const auto stride = inline_element->wire.size;
                        if (bytes->size % stride == 0) {
                            const auto count = bytes->size / stride;
                            c.observe_field(view,
                                record.at(field),
                                {.kind = ObservedField::Kind::array,
                                    .width = 8,
                                    .count = count,
                                    .stride = stride,
                                    .reader = inline_reader});
                            auto row = *bytes;
                            row.size = stride;
                            for (std::size_t index = 0; index < count; ++index, row.offset += stride) {
                                c.observe_layout(row, inline_element->wire.words);
                            }
                        }
                    }
                    continue;
                }

                std::uint32_t bytes;
                std::int32_t active;
                if (!c.field(view, record.at("serialized_size"), bytes, failure, external_reader) ||
                    !c.field(view, record.at("active"), active, failure, external_reader)) {
                    return false;
                }
                const auto offset = record.at(field);
                const bool has_bytes = active < layout.byte_source_below;
                const auto body = [&](Context &source, diagnostics::Failure &issue) {
                    std::optional<View> loaded;
                    return array(source, view, offset, 1, has_bytes ? bytes : 0, false, external_reader, loaded, issue);
                };
                const bool external = has_bytes && (flags & layout.external_mask);
                if (!(external ? c.with_stream(layout.external_stream, body, failure) : body(c, failure))) {
                    return false;
                }
                if (external && require_extent) {
                    std::uint64_t owner;
                    if (!c.field(view, offset, owner, failure, external_reader)) {
                        return false;
                    }
                    if (owner) {
                        failure = c.failure(external_reader,
                            offset,
                            "unsupported_layout",
                            "Serialized extent after the stream 1 buffer post-processing call has not been verified");
                        return false;
                    }
                }
            }
            return true;
        }

        /// @brief Ragdoll 根与模型碰撞消费者共享同一物理记录。
        bool walk_ragdoll(Context &c, const iw_fastfile::PhysicsAssetLayouts &physics, diagnostics::Failure &failure) {
            const auto &layout = physics.ragdoll;
            const bool cod25 = c.input.source_changelist == layout.build_changelist;
            const bool extended = !cod25 && c.alternative(WireLayout::ragdoll);
            const auto &record = cod25 ? layout.cod25 : extended ? layout.extended : layout.root;
            const auto rva = cod25 ? 0x3881750u : extended ? 0x1f0b2f0u : 0x1e99870u;
            std::pair<View, bool> read;
            if (!c.read(record.size, read, failure)) {
                return false;
            }
            const auto [view, recurse] = read;
            if (!recurse) {
                return true;
            }
            c.observe_layout(view, record.words);
            return c.with_stream(record.child_stream, [&](Context &body, diagnostics::Failure &issue) {
                for (const auto step : record.read_order) {
                    const auto field = iw_fastfile::ragdoll_ff25_children[step];
                    const auto offset = record.at(field);
                    if (field == "descriptor") {
                        View descriptor;
                        if (!body.subview(view, offset, physics.ragdoll.descriptor.size, descriptor, issue, rva) ||
                            !ragdoll_descriptor(body, descriptor, physics.ragdoll, issue)) {
                            return false;
                        }
                    } else if (field == "bone_data") {
                        if (!counted<std::uint8_t>(body,
                                view,
                                offset,
                                record.count_at(field),
                                physics.ragdoll.bone_stride,
                                false,
                                rva,
                                issue)) {
                            return false;
                        }
                    } else if (!body.asset_pointer(view,
                                   offset,
                                   physics.model_collision.physics_kind,
                                   cod25 ? 0x387cb50 : 0x1e214d0,
                                   issue)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
    }

    bool feature_settings_supports(std::uint32_t kind) {
        return kind == 134 ||
            (kind != 76 && std::ranges::find(feature_layout_kinds, kind) != std::end(feature_layout_kinds));
    }

    bool read_feature_record(Context &context, View view, const FeatureRecord &record, diagnostics::Failure &failure) {
        return configured_feature(context, view, record, failure);
    }

    bool read_feature_step(
        Context &context, View view, const FeatureRecord &record, std::size_t step, diagnostics::Failure &failure) {
        return configured_feature(context, view, record, failure, 0, {}, step, step + 1);
    }

    bool read_feature_array(
        Context &context, View view, const FeatureField &field, const Child &child, diagnostics::Failure &failure) {
        const auto *element = field.element;
        return configured_array(context, view, field, field.rva, field.stride, {}, element, child, failure);
    }

    bool walk_feature_settings(Context &c, diagnostics::Failure &failure) {
        const auto &profile = *c.input.model_layouts;
        if (c.kind == 134) {
            if (!profile.physics_asset_failure.code.empty()) {
                failure = profile.physics_asset_failure;
                return false;
            }
            return walk_ragdoll(c, profile.physics_asset, failure);
        }
        if (!profile.feature_failure.code.empty()) {
            failure = profile.feature_failure;
            return false;
        }
        const auto found = profile.features.roots.find(c.kind);
        if (found == profile.features.roots.end()) {
            failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message(
                    "message.feature-settings.feature_settings_reader_has_not_been_migrated"));
            return false;
        }
        return configured_feature_root(c, found->second, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
