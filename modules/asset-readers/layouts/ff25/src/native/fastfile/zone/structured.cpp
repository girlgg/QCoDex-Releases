#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "auxiliary.hpp"
#include "tables.hpp"
#include "../../model_record.hpp"
#include <tuple>
#include <array>
#include <span>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {


        // feature_inputs.rs checks size only after begin and an optional inline gate.
        bool data_reference(Context &c,
            View v,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, count, stride, gate, rva, child, false, validation, operation_failure);
        }
        template<bool properties = false> bool data_array(Context &, View, diagnostics::Failure &operation_failure);
        template<bool properties> bool data_object(Context &, View, diagnostics::Failure &operation_failure);

        /// @brief 属性读取器在槽非空时才读取计数，普通 DataArray 总是读取声明计数。
        template<bool properties>
        bool data_array_count(Context &c,
            View view,
            const iw_fastfile::RecordLayout &layout,
            std::string_view field,
            std::uint32_t rva,
            std::optional<std::uint32_t> &count,
            diagnostics::Failure &failure) {
            if constexpr (properties) {
                std::uint64_t token;
                if (!c.field(view, layout.at(field), token, failure, rva)) {
                    return false;
                }
                if (!token) {
                    return true;
                }
            }
            return c.field(view, layout.count_at(field), count.emplace(), failure, rva);
        }
        bool data_string(Context &c, View view, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->features.data.string;
            c.observe_layout(view, layout.words);
            return string_field(c, view, layout.at("text"), 0x1ea2130, failure);
        }
        bool data_string_wrapper(Context &c, View view, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->features.data;
            c.observe_layout(view, layout.string_wrapper.words);
            return data_reference(c,
                view,
                layout.string_wrapper.at("record"),
                1,
                layout.string.size,
                true,
                0x1ea2030,
                failure,
                data_string);
        }
        bool data_string_24(Context &c, View view, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->features.data;
            c.observe_layout(view, layout.string_wrapper_extended.words);
            return data_reference(c,
                view,
                layout.string_wrapper_extended.at("record"),
                1,
                layout.string.size,
                true,
                0x1ea2320,
                failure,
                data_string);
        }
        template<bool properties>
        bool data_union(
            Context &ctx, View object, std::size_t slot, std::size_t tag_slot, diagnostics::Failure &failure) {
            constexpr auto rva = 0x1ea3500;
            const auto &layout = ctx.input.model_layouts->features.data;
            return ctx.with_recursion(rva, [&](Context &c, diagnostics::Failure &issue) -> bool {
                std::uint8_t tag;
                if (!c.field(object, tag_slot, tag, issue, rva)) {
                    return false;
                }
                if constexpr (properties) {
                    View value;
                    if (!c.subview(object, slot, sizeof(std::uint64_t), value, issue, rva)) {
                        return false;
                    }
                    object = value;
                    slot = 0;
                }
                const auto branch = layout.branches.find(tag);
                if (branch == layout.branches.end()) {
                    return true;
                }
                std::size_t size = 0;
                Child child;
                using Target = FeatureDataLayouts::Child;
                switch (branch->second.child) {
                case Target::string:
                    size = layout.string.size;
                    child = data_string;
                    break;
                case Target::array:
                    size = layout.array.size;
                    child = data_array<properties>;
                    break;
                case Target::object:
                    size = layout.object.size;
                    child = data_object<properties>;
                    break;
                case Target::string_wrapper:
                    size = layout.string_wrapper.size;
                    child = data_string_wrapper;
                    break;
                case Target::string_wrapper_extended:
                    size = layout.string_wrapper_extended.size;
                    child = data_string_24;
                    break;
                }
                return data_reference(c, object, slot, 1, size, branch->second.gated, rva, issue, child);
            }, failure);
        }
        template<bool properties> bool data_value(Context &c, View view, diagnostics::Failure &failure) {
            const auto &value = c.input.model_layouts->features.data.value;
            c.observe_layout(view, value.words);
            return data_union<properties>(c, view, value.at("payload"), value.at("tag"), failure);
        }
        template<bool properties> bool data_array(Context &ctx, View object, diagnostics::Failure &failure) {
            constexpr auto rva = 0x1ea2a60;
            const auto &configuration = *ctx.input.model_layouts;
            if (!configuration.feature_failure.code.empty()) {
                failure = configuration.feature_failure;
                return false;
            }
            const auto &layout = configuration.features.data;
            const auto &array = layout.array;
            ctx.observe_layout(object, array.words);
            return ctx.with_recursion(rva, [&](Context &c, diagnostics::Failure &issue) -> bool {
                for (const auto step : array.read_order) {
                    const auto field = feature_data_array_children[step];
                    std::optional<std::uint32_t> count;
                    if (!data_array_count<properties>(c, object, array, field, rva, count, issue)) {
                        return false;
                    }
                    if (!count) {
                        continue;
                    }
                    const bool values = field == "values";
                    const auto size = values ? layout.value.size : layout.word.size;
                    const Child child = values ? Child{data_value<properties>} : Child{};
                    if (!data_reference(c, object, array.at(field), *count, size, true, rva, issue, child)) {
                        return false;
                    }
                }
                return true;
            }, failure);
        }
        template<bool properties> bool data_array_pointer(Context &c, View view, diagnostics::Failure &failure) {
            const auto &layout = c.input.model_layouts->features.data;
            c.observe_layout(view, layout.pointer.words);
            return data_reference(c,
                view,
                layout.pointer.at("record"),
                1,
                layout.array.size,
                true,
                0x1ea3190,
                failure,
                data_array<properties>);
        }
        template<bool properties> bool data_entry(Context &c, View view, diagnostics::Failure &failure) {
            constexpr auto rva = 0x1ea2520;
            const auto &layout = c.input.model_layouts->features.data;
            const auto &entry = layout.entry;
            c.observe_layout(view, entry.words);
            for (const auto step : entry.read_order) {
                const auto field = feature_data_entry_children[step];
                if (field == "payload") {
                    if (!data_union<properties>(c, view, entry.at(field), entry.at("tag"), failure)) {
                        return false;
                    }
                    continue;
                }
                std::optional<std::uint32_t> count;
                if (!data_array_count<properties>(c, view, entry, field, rva, count, failure)) {
                    return false;
                }
                if (!count) {
                    continue;
                }
                const bool values = field == "values";
                const auto size = values  ? layout.value.size
                    : field == "array_10" ? layout.word.size
                                          : layout.index.size;
                const Child child = values ? Child{data_value<properties>} : Child{};
                if (!data_reference(c, view, entry.at(field), *count, size, true, rva, failure, child)) {
                    return false;
                }
            }
            return true;
        }
        template<bool properties> bool data_entry_array(Context &c, View view, diagnostics::Failure &failure) {
            constexpr auto rva = 0x1ea28d0;
            const auto &layout = c.input.model_layouts->features.data;
            c.observe_layout(view, layout.entry_list.words);
            std::optional<std::uint32_t> count;
            return data_array_count<properties>(c, view, layout.entry_list, "entries", rva, count, failure) &&
                (!count ||
                    data_reference(c,
                        view,
                        layout.entry_list.at("entries"),
                        *count,
                        layout.entry.size,
                        true,
                        rva,
                        failure,
                        data_entry<properties>));
        }
        template<bool properties> bool data_object(Context &ctx, View view, diagnostics::Failure &failure) {
            constexpr auto rva = 0x1ea3190;
            const auto &layout = ctx.input.model_layouts->features.data;
            const auto &object = layout.object;
            ctx.observe_layout(view, object.words);
            const auto read_children = [&](Context &c, diagnostics::Failure &issue) {
                std::uint8_t tag = 0;
                if constexpr (properties) {
                    if (!c.field(view, object.at("tag"), tag, issue, rva)) {
                        return false;
                    }
                }
                for (const auto step : object.read_order) {
                    const auto field = feature_data_object_children[step];
                    std::optional<std::uint32_t> count;
                    if (!data_array_count<properties>(c, view, object, field, rva, count, issue)) {
                        return false;
                    }
                    if (!count) {
                        continue;
                    }
                    Child child = data_entry_array<properties>;
                    auto stride = layout.entry_list.size;
                    if (field == "arrays") {
                        if constexpr (!properties) {
                            if (!c.field(view, object.at("tag"), tag, issue, rva)) {
                                return false;
                            }
                        }
                        child = tag == layout.nested_array_tag ? Child{data_array_pointer<properties>} : Child{};
                        stride = layout.pointer.size;
                    }
                    if (!data_reference(c, view, object.at(field), *count, stride, true, rva, issue, child)) {
                        return false;
                    }
                }
                return true;
            };
            if constexpr (properties) {
                return read_children(ctx, failure);
            }
            return ctx.with_recursion(rva, read_children, failure);
        }

        bool table_row(Context &c, View row, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.string_table_row;
            for (const auto step : layout.read_order) {
                const auto field = string_table_row_children[step];
                const auto slot = layout.at(field);
                const bool value_field = field == "values";
                const auto rva = value_field ? 0x1edb110u : 0x1edae90u;
                std::uint8_t tag = 0;
                if (value_field && !c.field(row, layout.at("tag"), tag, failure, rva)) {
                    return false;
                }
                std::uint64_t token;
                if (!c.field(row, slot, token, failure, rva)) {
                    return false;
                }
                if (!token) {
                    continue;
                }
                std::uint16_t count;
                if (!c.field(row, layout.count_at(field), count, failure, rva)) {
                    return false;
                }
                const auto value = layouts.string_table_values[tag];
                const auto stride = value_field ? value.stride : layouts.string_table_index_stride;
                Child child;
                if (value_field && value.string) {
                    child = [](Context &context, View element, diagnostics::Failure &issue) {
                        return string_field(context, element, 0, 0x1e07a10, issue);
                    };
                }
                if (!data_reference(c, row, slot, count, stride, true, rva, failure, child)) {
                    return false;
                }
            }
            return true;
        }
        bool string_table(Context &c, View root, diagnostics::Failure &failure) {
            const auto &layouts = *c.input.model_layouts;
            const auto &layout = layouts.string_table;
            for (const auto step : layout.read_order) {
                const auto field = string_table_children[step];
                const auto slot = layout.at(field);
                std::uint64_t token;
                if (!c.field(root, slot, token, failure, 0x1edb5d0)) {
                    return false;
                }
                if (!token) {
                    continue;
                }
                std::int32_t elements;
                if (!c.field(root, layout.count_at(field), elements, failure, 0x1edb5d0)) {
                    return false;
                }
                const auto count = static_cast<std::size_t>(static_cast<std::int64_t>(elements));
                const bool records = field == "records";
                const auto stride = records ? layouts.string_table_row.size : layouts.string_table_aux_stride;
                if (!data_reference(
                        c, root, slot, count, stride, true, 0x1edb5d0, failure, records ? Child{table_row} : Child{})) {
                    return false;
                }
            }
            return true;
        }
    } // namespace
    bool read_feature_data_array(Context &c, View v, diagnostics::Failure &operation_failure) {
        return data_array(c, v, operation_failure);
    }
    bool read_feature_property_array(Context &context, View view, diagnostics::Failure &failure) {
        return data_array<true>(context, view, failure);
    }
    bool read_feature_data_field(Context &context,
        View parent,
        std::size_t offset,
        std::uint32_t rva,
        diagnostics::Failure &failure,
        std::string_view observed_name) {
        const auto &configuration = *context.input.model_layouts;
        if (!configuration.feature_failure.code.empty()) {
            failure = configuration.feature_failure;
            return false;
        }
        View record;
        if (!context.subview(parent, offset, configuration.features.data.array.size, record, failure, rva)) {
            return false;
        }
        if (!observed_name.empty()) {
            context.observe_embedded(parent, record, observed_name);
        }
        return data_array(context, record, failure);
    }
    bool structured_supports(std::uint32_t kind) {
        return kind == 66;
    }
    bool walk_structured(Context &ctx, diagnostics::Failure &failure) {
        const auto &layouts = *ctx.input.model_layouts;
        if (!layouts.string_table_failure.code.empty()) {
            failure = layouts.string_table_failure;
            return false;
        }
        const auto &layout = layouts.string_table;
        std::pair<View, bool> loaded;
        if (!ctx.read(layout.size, loaded, failure)) {
            return false;
        }
        const auto [header, recurse] = loaded;
        return !recurse || ctx.with_stream(layout.child_stream, [&](Context &body, diagnostics::Failure &issue) {
            return string_table(body, header, issue);
        }, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
