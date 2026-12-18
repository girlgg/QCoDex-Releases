#include "structured_layouts.hpp"
#include "structured_table_fields.hpp"
#include "structured_scripts.hpp"
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <bit>
#include <format>

namespace qcodex::asset_readers::ff24::native::serialization {
    namespace {
        using Value = glz::generic_sorted_u64;
        constexpr auto code = "invalid_ff24_structured_layout";
        constexpr auto filename = "ff24-configuration.toml";

        const Value *member(const Value &table, std::string_view key) {
            return table.is_object() && table.contains(key) ? &table.at(key) : nullptr;
        }

        template<class Integer> bool number(const Value &table, std::string_view key, Integer &output) {
            const auto *value = member(table, key);
            return value && qcodex::serialization::read_integer_value(*value, output);
        }

        bool flag(const Value &table, std::string_view key, bool &output) {
            const auto *value = member(table, key);
            if (!value) {
                return true;
            }
            if (!value->is_boolean()) {
                return false;
            }
            output = value->get_boolean();
            return true;
        }

        bool water_projections(const StructuredLayouts &layouts) {
            const auto system = layouts.find("WaterSystem");
            const auto visibility = layouts.find("WaterVisibility");
            const auto *embedded = system == layouts.end() ? nullptr : system->second.child("grid");
            if (!embedded || embedded->action != StructuredAction::embedded || visibility == layouts.end()) {
                return false;
            }
            const auto &grid = *embedded->element;
            const auto *providers = grid.child("providers");
            const auto *tiles = grid.child("grid_tile_records");
            const auto *shader_rows = grid.child("grid_tile_shader_records");
            const auto *indices = grid.child("grid_record_indices");
            const auto rows = [](const StructuredField *field, std::size_t count_width) {
                return field && field->action == StructuredAction::array && field->element && !field->fixed_count &&
                    field->count_width == count_width && !field->signed_count;
            };
            const auto words =
                [](const StructuredRecord &record, std::size_t width, std::initializer_list<std::string_view> names) {
                return std::ranges::all_of(names, [&](const auto name) {
                    const auto found = record.layout.fields.find(name);
                    return found != record.layout.fields.end() && !found->second.padding &&
                        found->second.width == width;
                });
            };
            const auto images = [&](const StructuredField *field) {
                return rows(field, 4) && field->element->fields.size() == 1 &&
                    field->element->fields.front().action == StructuredAction::asset &&
                    !field->element->fields.front().kind_from_parent && field->element->fields.front().kind == 21;
            };
            const auto lanes = [&](const StructuredField *field, std::size_t width) {
                return field && field->action == StructuredAction::inline_array && field->fixed_count &&
                    words(*field->element, width, {"value"});
            };
            if (!rows(providers, 4) || !rows(tiles, 4) || !rows(shader_rows, 4) || !rows(indices, 0) ||
                indices->count_terms.empty() || !words(*indices->element, 4, {"tile_index"}) ||
                !words(grid,
                    4,
                    {"origin_x",
                        "origin_y",
                        "tile_size",
                        "flow_velocity",
                        "grid_width",
                        "grid_height",
                        "height_extent"}) ||
                !grid.constants.contains("empty_tile_index") || !images(providers->element->child("images")) ||
                !images(grid.child("optical_images")) || !images(grid.child("alternate_images"))) {
                return false;
            }
            const auto &tile = *tiles->element;
            const auto &shader = *shader_rows->element;
            for (const auto name :
                {"code_image_selector", "unbound_texture_selector", "alternate_pool_mask", "texture_index_mask"}) {
                if (!tile.constants.contains(name) || tile.constants.at(name) > UINT16_MAX) {
                    return false;
                }
            }
            const auto &vis = visibility->second;
            for (const auto name :
                {"moving_normal", "projected_foam", "surface_color", "local_foam_detail", "local_foam_direction"}) {
                const auto *image = vis.child(name);
                if (!image || image->action != StructuredAction::asset || image->kind_from_parent ||
                    image->kind != 21) {
                    return false;
                }
            }
            return words(tile,
                       2,
                       {"provider_index",
                           "coverage_selector",
                           "height_selector",
                           "wave_depth_selector",
                           "flow_selector",
                           "depth_selector",
                           "film_selector"}) &&
                lanes(tile.child("optical_selectors"), 2) &&
                words(shader,
                    4,
                    {"origin_x",
                        "origin_y",
                        "origin_z",
                        "height_scale",
                        "wave_depth_scale",
                        "wave_depth_bias",
                        "mask_layer",
                        "height_layer",
                        "wave_depth_layer",
                        "flow_layer",
                        "depth_layer",
                        "film_layer"}) &&
                lanes(shader.child("optical_layers"), 4) &&
                words(vis, 1, {"moving_normal_gate_a", "moving_normal_gate_b"});
        }

        bool read_condition(const Value &rule, const StructuredRecord &record, StructuredField::Condition &output) {
            const auto *name = member(rule, "field");
            const auto *values = member(rule, "values");
            const auto &fields = record.layout.fields;
            const auto field = name && name->is_string() ? fields.find(name->get_string()) : fields.end();
            if (field == fields.end() || field->second.padding || !std::has_single_bit(field->second.width) ||
                field->second.width > 8 || !values || !values->is_array() || values->get_array().empty() ||
                !flag(rule, "exclude", output.exclude)) {
                return false;
            }
            const auto width = field->second.width;
            const auto limit = width == 8 ? UINT64_MAX : (std::uint64_t{1} << (width * 8)) - 1;
            output.offset = field->second.offset;
            output.width = width;
            output.mask = limit;
            if (member(rule, "mask") &&
                (!number(rule, "mask", output.mask) || !output.mask || (output.mask & ~limit))) {
                return false;
            }
            for (const auto &entry : values->get_array()) {
                std::uint64_t value;
                if (!qcodex::serialization::read_integer_value(entry, value) || (value & ~output.mask)) {
                    return false;
                }
                output.values.push_back(value);
            }
            return true;
        }

        bool count_product(const Value &rule, const StructuredRecord &owner, StructuredField &field) {
            const auto &terms = rule.at("count_terms");
            if (!field.eager_count || field.signed_count || !terms.is_array() || terms.get_array().empty() ||
                terms.get_array().size() > 8 || member(rule, "count") || member(rule, "count_width") ||
                member(rule, "fixed_count") || member(rule, "count_factors") || member(rule, "count_if_nonzero") ||
                member(rule, "count_add")) {
                return false;
            }
            if (member(rule, "count_product_width")) {
                std::size_t width;
                if (!number(rule, "count_product_width", width) || !std::has_single_bit(width) || width > 8) {
                    return false;
                }
                field.count_mask = width == 8 ? UINT64_MAX : (std::uint64_t{1} << (width * 8)) - 1;
            } else if (terms.get_array().size() != 1) {
                return false;
            }
            if (member(rule, "count_divisor") &&
                (!number(rule, "count_divisor", field.count_divisor) || !field.count_divisor)) {
                return false;
            }
            if ((member(rule, "count_bias") && !number(rule, "count_bias", field.count_bias)) ||
                (member(rule, "count_post_bias") && !number(rule, "count_post_bias", field.count_post_bias))) {
                return false;
            }
            if (const auto *conditional_bias = member(rule, "count_bias_if_nonzero")) {
                if (!field.count_bias || !conditional_bias->is_boolean()) {
                    return false;
                }
                field.count_bias_if_nonzero = conditional_bias->get_boolean();
            }
            for (const auto &term : terms.get_array()) {
                if (!field.count_expression.empty()) {
                    field.count_expression += " × ";
                }
                std::uint64_t literal;
                if (qcodex::serialization::read_integer_value(term, literal)) {
                    field.count_terms.push_back({.literal = literal});
                    field.count_expression += std::to_string(literal);
                    continue;
                }
                const auto *difference = member(term, "difference");
                const auto *sum = member(term, "sum");
                if (difference && sum) {
                    return false;
                }
                if (const auto *operands = difference ? difference : sum) {
                    const auto *first = member(*operands, "first");
                    const auto *last = member(*operands, "last");
                    const auto &fields = owner.layout.fields;
                    const auto start = first && first->is_string() ? fields.find(first->get_string()) : fields.end();
                    const auto end = last && last->is_string() ? fields.find(last->get_string()) : fields.end();
                    if (start == fields.end() || end == fields.end() || start->second.padding || end->second.padding ||
                        start->second.width != end->second.width || !std::has_single_bit(end->second.width) ||
                        end->second.width > 8) {
                        return false;
                    }
                    field.count_terms.push_back({.offset = end->second.offset,
                        .width = end->second.width,
                        .left_operand = start->second.offset,
                        .difference = difference != nullptr});
                    field.count_expression += difference ? std::format("({} - {})", end->first, start->first)
                                                         : std::format("({} + {})", start->first, end->first);
                    continue;
                }
                const auto *reference = member(term, "parent");
                const auto *name = reference ? reference : &term;
                std::size_t steps = reference ? 1 : 0;
                if (reference && reference->is_object()) {
                    name = member(*reference, "field");
                    if (!number(*reference, "depth", steps) || !steps || steps >= 64) {
                        return false;
                    }
                }
                const auto *record = &owner;
                for (std::size_t step = 0; record && step < steps; ++step) {
                    record = record->count_parent;
                }
                if (!record || !name || !name->is_string()) {
                    return false;
                }
                const auto scalar = record->layout.fields.find(name->get_string());
                if (scalar == record->layout.fields.end() || scalar->second.padding ||
                    !std::has_single_bit(scalar->second.width) || scalar->second.width > 8) {
                    return false;
                }
                field.count_terms.push_back({scalar->second.offset, scalar->second.width, steps});
                for (std::size_t step = 0; step < steps; ++step) {
                    field.count_expression += "parent.";
                }
                field.count_expression += scalar->first;
            }
            if (field.count_bias) {
                field.count_expression = std::format("({} + {}{})",
                    field.count_expression,
                    field.count_bias,
                    field.count_bias_if_nonzero ? " if nonzero" : "");
            }
            if (field.count_divisor != 1) {
                field.count_expression = std::format("floor({} / {})", field.count_expression, field.count_divisor);
            }
            if (field.count_post_bias) {
                field.count_expression = std::format("({} + {})", field.count_expression, field.count_post_bias);
            }
            return true;
        }

        bool read_field(const Value &rule,
            std::string_view record_name,
            std::string_view name,
            const StructuredLayouts &layouts,
            const iw_fastfile::RecordLayoutReader &reader,
            StructuredRecord &record,
            StructuredField &output,
            diagnostics::Failure &failure) {
            const auto *action = member(rule, "action");
            const auto invalid = [&]() {
                failure = {code, std::format("Invalid FF24 child {}.{}", record_name, name)};
                return false;
            };
            if (!action || !action->is_string()) {
                return invalid();
            }
            output.name = name;
            output.offset = record.layout.at(name);
            const auto verb = action->get_string();
            if (const auto *condition = member(rule, "when");
                condition && !read_condition(*condition, record, output.when.emplace())) {
                return invalid();
            }
            if (member(rule, "stream")) {
                std::size_t stream;
                if ((verb != "payload" && verb != "array") || !number(rule, "stream", stream) || stream >= 16) {
                    return invalid();
                }
                output.stream = stream;
            }
            if (verb == "asset") {
                output.action = StructuredAction::asset;
                if (const auto *kind = member(rule, "kind_from_parent")) {
                    if (!kind->is_string() || !record.count_parent || member(rule, "kind")) {
                        return invalid();
                    }
                    const auto &fields = record.count_parent->layout.fields;
                    const auto scalar = fields.find(kind->get_string());
                    if (scalar == fields.end() || scalar->second.padding ||
                        !std::has_single_bit(scalar->second.width) || scalar->second.width > 4) {
                        return invalid();
                    }
                    output.kind_from_parent = &scalar->second;
                    return true;
                }
                return (number(rule, "kind", output.kind) && output.kind < asset_types.size()) || invalid();
            }
            if (verb == "indexed_array") {
                const auto *counts = member(rule, "counts");
                if (!counts || !counts->is_string() || !record.count_parent ||
                    !number(rule, "alignment", output.alignment) || !std::has_single_bit(output.alignment) ||
                    output.alignment > 4096 || !number(rule, "stride", output.stride) || !output.stride ||
                    output.stride > 65536) {
                    return invalid();
                }
                output.action = StructuredAction::indexed_array;
                output.indexed_count_name = counts->get_string();
                output.count_expression = std::format("bound parent.{}[row index]", output.indexed_count_name);
                return true;
            }
            if (verb == "cstring") {
                output.action = StructuredAction::cstring;
                return true;
            }
            if (verb == "script_string") {
                output.action = StructuredAction::script_string;
                return record.layout.fields.find(name)->second.width == 4 || invalid();
            }
            if (verb == "linked_records") {
                const auto *element_name = member(rule, "element");
                const auto *next_name = member(rule, "next");
                const auto element = element_name && element_name->is_string()
                    ? layouts.find(element_name->get_string())
                    : layouts.end();
                if (element == layouts.end() || element->second.root || !next_name || !next_name->is_string() ||
                    !number(rule, "alignment", output.alignment) || !std::has_single_bit(output.alignment) ||
                    output.alignment > 4096) {
                    return invalid();
                }
                const auto next = element->second.layout.fields.find(next_name->get_string());
                if (next == element->second.layout.fields.end() || next->second.width != 8 || next->second.padding) {
                    return invalid();
                }
                output.action = StructuredAction::linked_records;
                output.element = &element->second;
                output.stride = element->second.layout.size;
                output.next_offset = next->second.offset;
                return true;
            }
            if (verb == "data_reference" || verb == "streamed_payload") {
                const auto *flags = member(rule, "flags");
                const auto &fields = record.layout.fields;
                const auto storage = flags && flags->is_string() ? fields.find(flags->get_string()) : fields.end();
                const auto alignment = [](std::size_t value) {
                    return std::has_single_bit(value) && value <= 4096;
                };
                if (storage == fields.end() || storage->second.padding || storage->second.width != 4 ||
                    !number(rule, "payload_mask", output.payload_mask) || !output.payload_mask ||
                    !number(rule, "alignment", output.alignment) || !alignment(output.alignment)) {
                    return invalid();
                }
                output.flags_offset = storage->second.offset;
                output.count_width = 4;
                if (!reader.array_count(record_name, name, output.count_width, record.layout, failure)) {
                    return false;
                }
                output.count_offset = record.layout.count_at(name);
                if (verb == "data_reference") {
                    output.action = StructuredAction::data_reference;
                    return true;
                }
                const auto *inline_flags = member(rule, "inline_flags");
                const auto selector =
                    inline_flags && inline_flags->is_string() ? fields.find(inline_flags->get_string()) : fields.end();
                if (selector == fields.end() || selector->second.padding ||
                    !number(rule, "inline_flags_width", output.selector_width) ||
                    !std::has_single_bit(output.selector_width) || output.selector_width > selector->second.width ||
                    output.selector_width > 4 || !number(rule, "inline_mask", output.inline_mask) ||
                    !output.inline_mask || !number(rule, "inline_stream", output.inline_stream) ||
                    output.inline_stream >= 16 || !number(rule, "inline_alignment", output.inline_alignment) ||
                    !alignment(output.inline_alignment)) {
                    return invalid();
                }
                output.action = StructuredAction::streamed_payload;
                output.selector_offset = selector->second.offset;
                return true;
            }
            if (verb == "selected_payload") {
                const auto *branches = member(rule, "alternatives");
                if (!branches || !branches->is_array() || branches->get_array().empty()) {
                    return invalid();
                }
                output.action = StructuredAction::selected_payload;
                if (const auto *selector = member(rule, "selector")) {
                    const auto local = selector->is_string() ? record.layout.fields.find(selector->get_string())
                                                             : record.layout.fields.end();
                    if (local == record.layout.fields.end() || local->second.padding ||
                        !std::has_single_bit(local->second.width) || local->second.width > 8 ||
                        !flag(rule, "nonzero_selector", output.nonzero_selector)) {
                        return invalid();
                    }
                    output.selector_offset = local->second.offset;
                    output.selector_width = local->second.width;
                } else if (member(rule, "nonzero_selector")) {
                    return invalid();
                }
                for (const auto &branch : branches->get_array()) {
                    const auto *nested = member(branch, "record");
                    const auto element =
                        nested && nested->is_string() ? layouts.find(nested->get_string()) : layouts.end();
                    StructuredField::PayloadBranch payload;
                    std::uint64_t tag;
                    if (element == layouts.end() || element->second.root || !number(branch, "tag", tag) ||
                        (output.nonzero_selector && tag > 1) || !number(branch, "alignment", payload.alignment) ||
                        !std::has_single_bit(payload.alignment) || payload.alignment > 4096 ||
                        !flag(branch, "presence", payload.presence)) {
                        return invalid();
                    }
                    payload.element = &element->second;
                    if (!output.payloads.try_emplace(tag, payload).second) {
                        return invalid();
                    }
                }
                return true;
            }
            if (verb == "script_object") {
                output.action = StructuredAction::script_object;
                const auto *nested = member(rule, "record");
                return (nested && nested->is_string() && nested->get_string() == "ScriptObject") || invalid();
            }
            if (verb == "inline_array" || verb == "embedded") {
                const auto *nested = member(rule, "record");
                const auto element = nested && nested->is_string() ? layouts.find(nested->get_string()) : layouts.end();
                if (element == layouts.end() || element->second.root) {
                    return invalid();
                }
                output.element = &element->second;
                if (verb == "embedded") {
                    output.action = StructuredAction::embedded;
                    return !member(rule, "fixed_count") || invalid();
                }
                std::size_t count;
                if (!number(rule, "fixed_count", count) || !count) {
                    return invalid();
                }
                output.action = StructuredAction::inline_array;
                output.stride = element->second.layout.size;
                output.fixed_count = count;
                return true;
            }
            if (verb == "variant") {
                const auto *selector = member(rule, "selector");
                const auto *alternatives = member(rule, "alternatives");
                const auto selection = selector && selector->is_string()
                    ? record.layout.fields.find(selector->get_string())
                    : record.layout.fields.end();
                if (selection == record.layout.fields.end() || selection->second.padding ||
                    !std::has_single_bit(selection->second.width) || selection->second.width > 8 || !alternatives ||
                    !alternatives->is_array() || alternatives->get_array().empty()) {
                    return invalid();
                }
                output.action = StructuredAction::variant;
                output.selector_offset = selection->second.offset;
                output.selector_width = selection->second.width;
                if (member(rule, "selector_mask") &&
                    (!number(rule, "selector_mask", output.selector_mask) || !output.selector_mask ||
                        (output.selector_width < 8 && output.selector_mask >> (8 * output.selector_width)))) {
                    return invalid();
                }
                const auto available = record.layout.fields.find(name)->second.width;
                for (const auto &branch : alternatives->get_array()) {
                    std::uint64_t value;
                    const auto *nested = member(branch, "record");
                    const auto found =
                        nested && nested->is_string() ? layouts.find(nested->get_string()) : layouts.end();
                    if (!number(branch, "tag", value) || (value & ~output.selector_mask) ||
                        (output.selector_width < 8 && value >= (std::uint64_t{1} << (output.selector_width * 8))) ||
                        found == layouts.end() || found->second.root || found->second.layout.size > available ||
                        !output.alternatives.try_emplace(value, &found->second).second) {
                        return invalid();
                    }
                }
                return true;
            }
            if (verb == "notifications") {
                output.action = StructuredAction::notifications;
                if (!number(rule, "count_width", output.count_width) || !std::has_single_bit(output.count_width) ||
                    output.count_width > 8 || !flag(rule, "presence", output.presence)) {
                    return invalid();
                }
                if (!reader.array_count(record_name, name, output.count_width, record.layout, failure)) {
                    return false;
                }
                output.count_offset = record.layout.count_at(name);
                return true;
            }
            if ((verb != "array" && verb != "payload") || !number(rule, "alignment", output.alignment) ||
                !std::has_single_bit(output.alignment) || output.alignment > 4096 ||
                !flag(rule, "presence", output.presence) || !flag(rule, "signed_count", output.signed_count) ||
                !flag(rule, "eager_count", output.eager_count) ||
                !flag(rule, "read_empty_slot", output.read_empty_slot) || !flag(rule, "recursive", output.recursive)) {
                return invalid();
            }
            output.action = verb == "payload" ? StructuredAction::payload : StructuredAction::array;
            if (output.action == StructuredAction::payload && (member(rule, "presence") || output.eager_count)) {
                return invalid();
            }
            if (const auto *bound = member(rule, "count_from")) {
                const auto *array = member(*bound, "array");
                const auto *field = member(*bound, "field");
                auto &count = output.bound_count.emplace();
                if (!array || !array->is_string() || !field || !field->is_string() ||
                    !number(*bound, "row", count.row) || output.action != StructuredAction::array || !output.presence ||
                    output.signed_count || member(rule, "count") || member(rule, "count_width") ||
                    member(rule, "count_terms") || member(rule, "fixed_count") || member(rule, "count_add") ||
                    member(rule, "count_factors") || member(rule, "count_if_nonzero") ||
                    member(rule, "count_round_up")) {
                    return invalid();
                }
                output.eager_count = true;
                count.array_name = array->get_string();
                count.field_name = field->get_string();
                output.count_expression = std::format("bound {}[{}].{}", count.array_name, count.row, count.field_name);
            } else if (member(rule, "count_terms")) {
                if (!count_product(rule, record, output)) {
                    return invalid();
                }
            } else if (member(rule, "count_product_width") || member(rule, "count_divisor") ||
                member(rule, "count_bias") || member(rule, "count_post_bias") ||
                member(rule, "count_bias_if_nonzero")) {
                return invalid();
            } else if (member(rule, "fixed_count")) {
                std::size_t count;
                if (output.action != StructuredAction::array || !number(rule, "fixed_count", count) ||
                    member(rule, "count") || member(rule, "count_width") || output.eager_count || output.signed_count) {
                    return invalid();
                }
                output.fixed_count = count;
            } else {
                if (!number(rule, "count_width", output.count_width) || !std::has_single_bit(output.count_width) ||
                    output.count_width > 8 ||
                    (output.action == StructuredAction::payload && output.signed_count && output.count_width != 4)) {
                    return invalid();
                }
                if (!reader.array_count(record_name, name, output.count_width, record.layout, failure)) {
                    return false;
                }
                output.count_offset = record.layout.count_at(name);
            }
            if (member(rule, "extra_count") &&
                (output.action != StructuredAction::array || output.count_width != 4 || output.eager_count ||
                    output.read_empty_slot || !number(rule, "extra_count", output.extra_count))) {
                return invalid();
            }
            if (output.read_empty_slot &&
                (output.action != StructuredAction::array || !output.signed_count || output.count_width != 4 ||
                    output.eager_count)) {
                return invalid();
            }
            if (member(rule, "count_round_up")) {
                if (!output.eager_count || output.signed_count || !output.count_terms.empty() ||
                    !number(rule, "count_round_up", output.count_round_up) ||
                    !std::has_single_bit(output.count_round_up) || output.count_round_up > 4096) {
                    return invalid();
                }
                output.count_expression =
                    std::format("round_up({}, {})", rule.at("count").get_string(), output.count_round_up);
            }
            if (const auto *addend = member(rule, "count_add")) {
                const auto field =
                    addend->is_string() ? record.layout.fields.find(addend->get_string()) : record.layout.fields.end();
                if (!output.eager_count || output.signed_count || output.count_width != 4 ||
                    member(rule, "count_round_up") || member(rule, "count_factors") ||
                    field == record.layout.fields.end() || field->second.padding ||
                    field->second.width != output.count_width) {
                    return invalid();
                }
                output.count_add = field->second.offset;
                output.count_expression = std::format("{} + {}", rule.at("count").get_string(), field->first);
            }
            if (output.eager_count && output.signed_count &&
                (!output.presence || output.count_width != 4 || member(rule, "count_factors") ||
                    member(rule, "count_if_nonzero"))) {
                return invalid();
            }
            if (const auto *dimensions = member(rule, "count_factors")) {
                if (!output.eager_count || member(rule, "count_round_up") || !dimensions->is_array() ||
                    dimensions->get_array().empty() || dimensions->get_array().size() > 8) {
                    return invalid();
                }
                output.count_expression = rule.at("count").get_string();
                for (const auto &factor : dimensions->get_array()) {
                    const auto value = factor.is_string() ? record.layout.fields.find(factor.get_string())
                                                          : record.layout.fields.end();
                    if (value == record.layout.fields.end() || value->second.width != output.count_width ||
                        value->second.padding) {
                        return invalid();
                    }
                    output.count_factors.push_back(value->second.offset);
                    output.count_expression += std::format(" × {}", value->first);
                }
            }
            if (const auto *condition = member(rule, "count_if_nonzero")) {
                const auto selector = condition->is_string() ? record.layout.fields.find(condition->get_string())
                                                             : record.layout.fields.end();
                if ((!output.eager_count && !output.read_empty_slot) || selector == record.layout.fields.end() ||
                    selector->second.width != 1 || selector->second.padding) {
                    return invalid();
                }
                output.count_if_nonzero = selector->second.offset;
                const auto expression =
                    output.count_expression.empty() ? rule.at("count").get_string() : output.count_expression;
                output.count_expression = std::format("{} != 0 ? {} : 0", selector->first, expression);
            }
            if (const auto *comparison = member(rule, "count_unless_equal")) {
                const auto other = comparison->is_string() ? record.layout.fields.find(comparison->get_string())
                                                           : record.layout.fields.end();
                const auto *count = member(rule, "count");
                if (!output.eager_count || output.signed_count || !output.count_expression.empty() || !count ||
                    !count->is_string() || other == record.layout.fields.end() || other->second.padding ||
                    other->second.width != output.count_width) {
                    return invalid();
                }
                output.count_unless_equal = other->second.offset;
                output.count_expression =
                    std::format("{} != {} ? {} : 0", count->get_string(), other->first, count->get_string());
            }
            if (const auto *element = member(rule, "element")) {
                const auto found = element->is_string() ? layouts.find(element->get_string()) : layouts.end();
                if (found == layouts.end() || found->second.root || member(rule, "stride") ||
                    (output.action == StructuredAction::payload && !found->second.layout.read_order.empty())) {
                    return invalid();
                }
                output.element = &found->second;
                output.stride = found->second.layout.size;
            } else if (!number(rule, "stride", output.stride) || !output.stride || output.stride > 65536) {
                return invalid();
            }
            if (output.recursive &&
                (output.action != StructuredAction::array || !output.element || !output.element->recursion_limit)) {
                return invalid();
            }
            if (const auto *alternative = member(rule, "alternative_element")) {
                const auto *nested = member(*alternative, "record");
                const auto element = nested && nested->is_string() ? layouts.find(nested->get_string()) : layouts.end();
                const auto *when = member(*alternative, "when");
                const auto *field = when ? member(*when, "field") : nullptr;
                const auto selector = field && field->is_string() ? record.layout.fields.find(field->get_string())
                                                                  : record.layout.fields.end();
                const auto *values = when ? member(*when, "values") : nullptr;
                if (!output.eager_count || output.signed_count || !output.count_terms.empty() || !output.element ||
                    element == layouts.end() || element->second.root || element->second.layout.size != output.stride ||
                    (output.recursive && !element->second.recursion_limit) || selector == record.layout.fields.end() ||
                    selector->second.padding || !std::has_single_bit(selector->second.width) ||
                    selector->second.width > 8 || !values || !values->is_array() || values->get_array().empty()) {
                    return invalid();
                }
                output.selector_offset = selector->second.offset;
                output.selector_width = selector->second.width;
                const auto limit =
                    output.selector_width == 8 ? UINT64_MAX : (std::uint64_t{1} << (8 * output.selector_width)) - 1;
                output.selector_mask = limit;
                if (member(*when, "mask") &&
                    (!number(*when, "mask", output.selector_mask) || !output.selector_mask ||
                        (output.selector_mask & ~limit))) {
                    return invalid();
                }
                for (const auto &step : values->get_array()) {
                    std::uint64_t value;
                    if (!qcodex::serialization::read_integer_value(step, value) || (value & ~output.selector_mask) ||
                        !output.alternatives.try_emplace(value, &element->second).second) {
                        return invalid();
                    }
                }
            }
            return true;
        }
    }

    const StructuredField *StructuredRecord::child(std::string_view name) const {
        const auto found = std::ranges::find(fields, name, &StructuredField::name);
        return found == fields.end() ? nullptr : &*found;
    }

    const StructuredRecord *StructuredField::alternative(std::uint64_t selector) const {
        const auto found = alternatives.find(selector & selector_mask);
        return found == alternatives.end() ? nullptr : found->second;
    }

    const StructuredRecord *StructuredField::array_element(std::uint64_t selector) const {
        const auto *selected = alternative(selector);
        return selected ? selected : element;
    }

    const StructuredField::PayloadBranch *StructuredField::payload_for(std::uint64_t selector) const {
        if (nonzero_selector) {
            selector = selector != 0;
        }
        const auto found = payloads.find(selector);
        return found == payloads.end() ? nullptr : &found->second;
    }

    bool load_structured_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        const ScriptLayouts &script,
        std::string &text,
        StructuredLayouts &output,
        diagnostics::Failure &failure) {
        Value document;
        if (!iw_fastfile::read_layout_document(config, executable_directory, filename, text, document, failure)) {
            return false;
        }
        unsigned version;
        const auto *structures = member(document, "struct");
        if (!structures || !structures->is_object() || structures->get_object().empty() ||
            !number(document, "schema_version", version) || version != 1) {
            failure = {code, "Missing FF24 configuration record layouts"};
            return false;
        }
        if (structures->contains("ScriptObject")) {
            failure = {code, "ScriptObject already has a declaration in the FF24 ScriptBundle layout"};
            return false;
        }
        auto shared_records = *structures;
        shared_records["ScriptObject"]["size"] = script.object.wire.size;
        const iw_fastfile::RecordLayoutReader reader{shared_records, filename, code};
        std::map<std::string, std::vector<std::string_view>, std::less<>> fields;
        for (const auto &[name, definition] : structures->get_object()) {
            const auto *declarations = member(definition, "fields");
            if (!declarations || !declarations->is_object()) {
                failure = {code, std::format("Missing FF24 configuration fields for {}", name)};
                return false;
            }
            auto &children = fields.try_emplace(name).first->second;
            std::vector<iw_fastfile::RecordLayoutReader::Width> widths;
            for (const auto &[field, spec] : declarations->get_object()) {
                if (const auto *action = member(spec, "action")) {
                    children.push_back(field);
                    if (action->is_string() && action->get_string() == "variant") {
                        std::size_t width;
                        if (!number(spec, "width", width)) {
                            failure = {code, std::format("Missing FF24 variant width for {}.{}", name, field)};
                            return false;
                        }
                        widths.emplace_back(field, width);
                    }
                    if (action->is_string() && action->get_string() == "script_object") {
                        widths.emplace_back(field, script.object.wire.size);
                    }
                    if (action->is_string() && action->get_string() == "script_string") {
                        widths.emplace_back(field, 4);
                    }
                    if (action->is_string() &&
                        (action->get_string() == "inline_array" || action->get_string() == "embedded")) {
                        const auto *nested = member(spec, "record");
                        const auto *element =
                            nested && nested->is_string() ? member(*structures, nested->get_string()) : nullptr;
                        std::size_t size, count = 1;
                        if (!element || !number(*element, "size", size) || !size ||
                            (action->get_string() == "inline_array" && !number(spec, "fixed_count", count)) || !count ||
                            count > iw_fastfile::RecordLayoutReader::max_size / size) {
                            failure = {code, std::format("Invalid FF24 embedded field {}.{}", name, field)};
                            return false;
                        }
                        widths.emplace_back(field, size * count);
                    }
                }
            }
            auto &record = output.try_emplace(name).first->second;
            record.name = name;
            record.root = member(definition, "child_stream") != nullptr;
            if (member(definition, "recursion_limit")) {
                std::size_t limit;
                if (record.root || !number(definition, "recursion_limit", limit) || !limit || limit > 256) {
                    failure = {code, std::format("Invalid FF24 recursion limit for {}", name)};
                    return false;
                }
                record.recursion_limit = limit;
            }
            if (const auto *constants = member(definition, "constants")) {
                if (!constants->is_object()) {
                    failure = {code, std::format("Invalid FF24 constants for {}", name)};
                    return false;
                }
                for (const auto &[key, entry] : constants->get_object()) {
                    auto &value = record.constants.try_emplace(key).first->second;
                    if (!qcodex::serialization::read_integer_value(entry, value)) {
                        failure = {code, std::format("Invalid FF24 constant {}.{}", name, key)};
                        return false;
                    }
                }
            }
            if (member(definition, "body_stream")) {
                std::size_t stream;
                if (record.root || !number(definition, "body_stream", stream) || stream >= 16) {
                    failure = {code, std::format("Invalid FF24 configuration body_stream for {}", name)};
                    return false;
                }
                record.body_stream = stream;
            }
            if (const auto *context = member(definition, "data_context")) {
                auto &values = record.data_context.emplace();
                if (record.root || !context->is_array() || context->get_array().size() != values.size()) {
                    failure = {code, std::format("Invalid FF24 data context for {}", name)};
                    return false;
                }
                for (std::size_t index = 0; index < values.size(); ++index) {
                    if (!qcodex::serialization::read_integer_value(context->get_array()[index], values[index])) {
                        failure = {code, std::format("Invalid FF24 data context slot for {}", name)};
                        return false;
                    }
                }
                if ((values[0] && (!std::has_single_bit(values[0]) || values[0] > 4096)) || values[1] > 16) {
                    failure = {code, std::format("Invalid FF24 data alignment or stream for {}", name)};
                    return false;
                }
            }
            if (!reader.record(name, record.root, children, widths, record.layout, failure)) {
                return false;
            }
            if (const auto *tree = member(definition, "tree_children")) {
                const auto *slot_name = member(*tree, "slot");
                const auto *count_name = member(*tree, "count");
                const auto &members = record.layout.fields;
                const auto slot =
                    slot_name && slot_name->is_string() ? members.find(slot_name->get_string()) : members.end();
                const auto count =
                    count_name && count_name->is_string() ? members.find(count_name->get_string()) : members.end();
                std::size_t alignment;
                if (record.root || slot == members.end() || slot->second.padding || slot->second.width != 8 ||
                    count == members.end() || count->second.padding ||
                    (count->second.width != 4 && count->second.width != 8) || !number(*tree, "alignment", alignment) ||
                    !std::has_single_bit(alignment) || alignment > 4096) {
                    failure = {code, std::format("Invalid FF24 tree children for {}", name)};
                    return false;
                }
                record.tree_children = StructuredRecord::TreeChildren{
                    slot->second.offset, count->second.offset, count->second.width, alignment};
            }
            if (const auto *selector = member(definition, "root_selector")) {
                const auto field = selector->is_string() ? record.layout.fields.find(selector->get_string())
                                                         : record.layout.fields.end();
                if (!record.root || field == record.layout.fields.end() || field->second.padding ||
                    !std::has_single_bit(field->second.width) || field->second.width > 8) {
                    failure = {code, std::format("Invalid FF24 root selector for {}", name)};
                    return false;
                }
                record.root_selector = &field->second;
            }
        }
        for (auto &[name, record] : output) {
            if (const auto *parent = member(structures->at(name), "count_parent")) {
                const auto found = parent->is_string() ? output.find(parent->get_string()) : output.end();
                if (record.root || found == output.end() || &found->second == &record) {
                    failure = {code, std::format("Invalid FF24 parent record for {}", name)};
                    return false;
                }
                record.count_parent = &found->second;
            }
        }
        for (auto &[name, record] : output) {
            const auto &children = fields.at(name);
            const auto &declarations = structures->at(name).at("fields");
            for (const auto step : record.layout.read_order) {
                const auto field = children[step];
                if (!read_field(declarations.at(field),
                        name,
                        field,
                        output,
                        reader,
                        record,
                        record.fields.emplace_back(),
                        failure)) {
                    return false;
                }
            }
            if (const auto *references = member(structures->at(name), "direct_reference_order")) {
                if (!references->is_array()) {
                    failure = {code, std::format("Invalid FF24 direct reference order for {}", name)};
                    return false;
                }
                for (const auto &reference : references->get_array()) {
                    const auto *field = reference.is_string() ? record.child(reference.get_string()) : nullptr;
                    if (!field ||
                        (field->action != StructuredAction::asset && field->action != StructuredAction::inline_array &&
                            field->action != StructuredAction::embedded) ||
                        std::ranges::find(record.direct_references, field) != record.direct_references.end()) {
                        failure = {code, std::format("Invalid FF24 direct reference in {}", name)};
                        return false;
                    }
                    record.direct_references.push_back(field);
                }
            }
        }
        for (auto &[name, record] : output) {
            if (record.tree_children &&
                (record.count_parent ||
                    std::ranges::find(record.fields, record.tree_children->slot, &StructuredField::offset) !=
                        record.fields.end())) {
                failure = {code, std::format("Invalid FF24 tree body for {}", name)};
                return false;
            }
            for (auto &field : record.fields) {
                if (field.element && field.element->tree_children &&
                    (field.action != StructuredAction::array || field.eager_count || field.fixed_count ||
                        field.signed_count || field.recursive || !field.presence || !field.alternatives.empty())) {
                    failure = {code, std::format("Invalid FF24 tree entry {}.{}", name, field.name)};
                    return false;
                }
                if (field.action == StructuredAction::linked_records &&
                    std::ranges::find(field.element->fields, field.next_offset, &StructuredField::offset) !=
                        field.element->fields.end()) {
                    failure = {code, std::format("FF24 {}.{} consumes its continuation twice", name, field.name)};
                    return false;
                }
                if (field.bound_count) {
                    auto &count = *field.bound_count;
                    const auto *array = record.child(count.array_name);
                    if (!array || array >= &field || array->action != StructuredAction::array || !array->element ||
                        !array->fixed_count || count.row >= *array->fixed_count || array->when) {
                        failure = {
                            code, std::format("FF24 {}.{} requires an earlier fixed bound array", name, field.name)};
                        return false;
                    }
                    const auto &fields = array->element->layout.fields;
                    const auto scalar = fields.find(count.field_name);
                    if (scalar == fields.end() || scalar->second.padding ||
                        !std::has_single_bit(scalar->second.width) || scalar->second.width > 8) {
                        failure = {
                            code, std::format("FF24 {}.{} requires a scalar in its bound count row", name, field.name)};
                        return false;
                    }
                    count.slot = array->offset;
                    count.offset = count.row * array->stride + scalar->second.offset;
                    count.width = scalar->second.width;
                }
                if (field.action != StructuredAction::indexed_array) {
                    continue;
                }
                const auto *counts = record.count_parent->child(field.indexed_count_name);
                if (!counts || counts->action != StructuredAction::array || counts->presence || counts->element ||
                    !std::has_single_bit(counts->stride) || counts->stride > 8) {
                    failure = {code, std::format("FF24 {}.{} lacks a bound parent count array", name, field.name)};
                    return false;
                }
                field.indexed_counts = counts;
            }
        }
        struct BodyShape {
            unsigned depth = 0;
            bool needs_root_selector = false;
        };
        std::map<const StructuredRecord *, BodyShape> depths;
        const auto element_depth =
            [&](const auto &self, const StructuredRecord &record, unsigned ancestors) -> BodyShape {
            if (ancestors >= 64) {
                return {};
            }
            const auto [entry, inserted] = depths.try_emplace(&record);
            if (!inserted) {
                return entry->second;
            }
            BodyShape shape{1};
            const auto visit = [&](const StructuredRecord &nested) {
                if (nested.count_parent && nested.count_parent != &record) {
                    return false;
                }
                const auto child = self(self, nested, ancestors + 1);
                if (!child.depth || child.depth >= 64) {
                    return false;
                }
                shape.depth = (std::max)(shape.depth, child.depth + 1);
                shape.needs_root_selector = shape.needs_root_selector || child.needs_root_selector;
                return true;
            };
            for (const auto &field : record.fields) {
                if (field.element && !field.recursive && !visit(*field.element)) {
                    return {};
                }
                for (const auto &[selector, child] : field.alternatives) {
                    if (!visit(*child)) {
                        return {};
                    }
                }
                for (const auto &[selector, branch] : field.payloads) {
                    if (!visit(*branch.element)) {
                        return {};
                    }
                    shape.needs_root_selector = shape.needs_root_selector || !field.selector_width;
                }
            }
            return entry->second = shape;
        };
        for (const auto &[name, record] : output) {
            const auto shape = element_depth(element_depth, record, 0);
            if (!shape.depth) {
                failure = {
                    code, std::format("FF24 configuration record {} has a recursive or excessive element chain", name)};
                return false;
            }
            if (record.root && shape.needs_root_selector && !record.root_selector) {
                failure = {code, std::format("FF24 configuration root {} has no selector for its payloads", name)};
                return false;
            }
        }
        const auto distribution = output.find("Distribution");
        const auto images = output.find("ImageArrayDescriptor");
        const auto *slots = images == output.end() ? nullptr : images->second.child("images");
        if (distribution == output.end() || distribution->second.root || images == output.end() ||
            images->second.root || !slots || slots->action != StructuredAction::array || !slots->element ||
            depths.at(&distribution->second).needs_root_selector || depths.at(&images->second).needs_root_selector) {
            failure = {code, "Missing FF24 shared distribution or image descriptors"};
            return false;
        }
        const auto typed_slot = [](const StructuredField *field, std::uint32_t kind) {
            return field && field->action == StructuredAction::asset && !field->kind_from_parent && field->kind == kind;
        };
        const auto typed_array = [&](const StructuredField *field, std::string_view entry, std::uint32_t kind) {
            return field && field->action == StructuredAction::array && field->element &&
                field->element->fields.size() == 1 && !field->fixed_count && !field->signed_count &&
                field->count_factors.empty() && !field->count_if_nonzero &&
                typed_slot(field->element->child(entry), kind);
        };
        const auto script_object = [](const StructuredField *field) {
            return field && field->action == StructuredAction::script_object;
        };
        const auto word = [](const StructuredRecord &record, std::string_view name) {
            const auto field = record.layout.fields.find(name);
            return field != record.layout.fields.end() && !field->second.padding && field->second.width == 8;
        };
        const auto list = output.find("OperatorList");
        const auto actor = output.find("Operator");
        const auto skin = output.find("OperatorSkin");
        if (!typed_array(slots, "image", 21) || list == output.end() || actor == output.end() || skin == output.end() ||
            !typed_array(list->second.child("field_20"), "field_00", 221) ||
            !typed_array(actor->second.child("skins"), "skin", 222) || !word(actor->second, "default_skin_key") ||
            !typed_slot(actor->second.child("image_0"), 21) || !typed_slot(actor->second.child("image_1"), 21) ||
            !script_object(actor->second.child("data_descriptor")) ||
            !script_object(skin->second.child("data_descriptor")) || !typed_slot(skin->second.child("image"), 21) ||
            !word(skin->second, "display_key") || !word(skin->second, "head_model_key") ||
            !word(skin->second, "body_model_key")) {
            failure = {code, "FF24 roster or image array lacks fields required by its typed consumers"};
            return false;
        }
        const auto inline_slots = [&](const StructuredField *field, std::uint32_t kind) {
            return field && field->action == StructuredAction::inline_array && field->element->fields.size() == 1 &&
                typed_slot(&field->element->fields.front(), kind);
        };
        const auto weapon = output.find("WeaponBlueprint");
        const auto attachment = output.find("AttachmentBlueprint");
        if (weapon == output.end() || attachment == output.end() || !typed_slot(weapon->second.child("model"), 9) ||
            !typed_slot(weapon->second.child("camo"), 118) || !inline_slots(weapon->second.child("attachments"), 60) ||
            !inline_slots(weapon->second.child("attachment_blueprints"), 164) ||
            !inline_slots(weapon->second.child("images"), 21) ||
            !script_object(weapon->second.child("data_descriptor")) ||
            !inline_slots(attachment->second.child("images"), 21) ||
            !inline_slots(attachment->second.child("reticles"), 105) ||
            !inline_slots(attachment->second.child("field_d0"), 81) ||
            !script_object(attachment->second.child("data_descriptor"))) {
            failure = {code, "FF24 blueprint lacks fields required by its typed consumers"};
            return false;
        }
        const auto &attachment_root = attachment->second;
        const auto mode = attachment_root.layout.fields.find("runtime_mode_selector");
        if (mode == attachment_root.layout.fields.end() || mode->second.padding || mode->second.width != 1 ||
            !typed_slot(attachment_root.child("world_model"), 9) ||
            !typed_slot(attachment_root.child("view_model"), 9)) {
            failure = {code, "FF24 attachment blueprint requires a byte-sized runtime mode selector"};
            return false;
        }
        for (const auto name : {"world_model",
                 "field_18",
                 "field_20",
                 "view_model",
                 "field_68",
                 "field_78",
                 "field_88",
                 "field_98",
                 "field_a8",
                 "field_138"}) {
            const auto *slot = attachment_root.child(name);
            if (!slot || slot->action != StructuredAction::asset) {
                failure = {code, std::format("FF24 attachment blueprint requires typed slot {}", name)};
                return false;
            }
        }
        const auto ai = output.find("AIType");
        const auto character = output.find("Character");
        const auto sized = [](const StructuredRecord &record, std::string_view name, std::size_t width) {
            const auto field = record.layout.fields.find(name);
            return field != record.layout.fields.end() && !field->second.padding && field->second.width == width;
        };
        const auto u32 = [&](const StructuredRecord &record, std::string_view name) {
            return sized(record, name, 4);
        };
        const auto cloud = output.find("VolumetricCloud");
        const auto hardware = output.find("HardwareConfig");
        const auto hardware_value = output.find("HardwareConfigValue");
        const auto *nodes = hardware == output.end() ? nullptr : hardware->second.child("nodes");
        const auto *conditions = nodes && nodes->element ? nodes->element->child("conditions") : nullptr;
        const auto *values = conditions && conditions->element ? conditions->element->child("values") : nullptr;
        if (cloud == output.end() || !typed_slot(cloud->second.child("field_08"), 21) ||
            !typed_slot(cloud->second.child("field_10"), 21) || !typed_slot(cloud->second.child("field_18"), 21) ||
            !sized(cloud->second, "noise_frequencies", 12) || !sized(cloud->second, "noise_velocity", 12) ||
            !sized(cloud->second, "minimum", 12) || !sized(cloud->second, "extent", 12) ||
            !sized(cloud->second, "color_rgb", 12) || !sized(cloud->second, "density", 8) ||
            !u32(cloud->second, "profile_limit") || !u32(cloud->second, "noise_exponent") || hardware == output.end() ||
            !u32(hardware->second, "selector") || !hardware->second.child("groups") || !values || !values->element ||
            !values->element->child("payload") || !sized(*nodes->element, "flags", 8) ||
            !nodes->element->child("names") || !conditions->element->child("names") || hardware_value == output.end() ||
            !sized(hardware_value->second, "name_key", 8) || !u32(hardware_value->second, "value_type") ||
            !sized(hardware_value->second, "string_flag_0", 1) || !hardware_value->second.child("name_0")) {
            failure = {code, "FF24 map environment lacks its original CloudVolume or HardwareConfig fields"};
            return false;
        }
        for (const auto name : {"environment_selector",
                 "environment_value_tag",
                 "string_available",
                 "boolean_value_type",
                 "scalar_value_type",
                 "resource_value_type"}) {
            if (!hardware->second.constants.contains(name)) {
                failure = {code, std::format("FF24 map environment lacks its HardwareConfig value {}", name)};
                return false;
            }
        }
        const auto grade = output.find("GradingClut");
        const auto fog = output.find("FogSpline");
        const auto gesture = output.find("Gesture");
        const auto blend = output.find("BlendSpace2D");
        const auto *bank = gesture == output.end() ? nullptr : gesture->second.child("animation_bank");
        if (grade == output.end() || !typed_slot(grade->second.child("field_10"), 21) ||
            !sized(grade->second, "color_encoding", 1) || fog == output.end() ||
            !typed_slot(fog->second.child("image"), 21) || !u32(fog->second, "start_distance") ||
            !u32(fog->second, "weighted_divisor_parameter") || !u32(fog->second, "range") || !bank ||
            bank->action != StructuredAction::array || !bank->fixed_count || !bank->element ||
            bank->element->fields.size() != 1 || !typed_slot(bank->element->child("animation"), 7) ||
            blend == output.end()) {
            failure = {code, "FF24 gameplay configuration lacks fields required by its typed consumers"};
            return false;
        }
        const auto &blend_root = blend->second;
        const auto *entries = blend_root.child("entries");
        const auto *indices = blend_root.child("triangle_indices");
        const auto mask = blend_root.constants.find("one_dimensional_mask");
        const auto blend_entry = [&](const StructuredRecord &entry, std::uint32_t kind) {
            const auto *values = entry.child("values");
            return typed_slot(entry.child("asset"), kind) && values && values->action == StructuredAction::embedded &&
                u32(*values->element, "alias_selector") && u32(*values->element, "coordinate_x") &&
                u32(*values->element, "coordinate_y");
        };
        if (!entries || entries->action != StructuredAction::array || !entries->element || entries->count_width != 4 ||
            entries->selector_width != 4 || !std::has_single_bit(entries->selector_mask) ||
            entries->alternatives.empty() || !blend_entry(*entries->element, 7) ||
            !std::ranges::all_of(entries->alternatives,
                [&](const auto &alternative) {
            return blend_entry(*alternative.second, 116);
        }) ||
            !indices || indices->action != StructuredAction::array || indices->count_width != 4 || !indices->element ||
            !u32(*indices->element, "value") || mask == blend_root.constants.end() || !mask->second ||
            mask->second > UINT32_MAX ||
            !std::ranges::all_of(blend_space_script_string_fields,
                [&](const auto name) {
            return u32(blend_root, name);
        }) ||
            !std::ranges::all_of(blend_space_range_fields, [&](const auto name) {
            return u32(blend_root, name);
        })) {
            failure = {code, "FF24 BlendSpace2D lacks the fields or branches used by animation queries"};
            return false;
        }
        if (ai == output.end() || character == output.end() || !u32(ai->second, "scriptstring_field_3c") ||
            !std::ranges::all_of(character_script_string_fields,
                [&](std::string_view name) {
            return u32(character->second, name);
        }) ||
            !script_object(ai->second.child("data_descriptor"))) {
            failure = {code, "FF24 AIType or Character lacks its declared ScriptString or ScriptObject storage"};
            return false;
        }
        const auto *array = ai->second.child("groups");
        const auto *embedded = ai->second.child("inline_group");
        if (!array || array->action != StructuredAction::array || !array->element || array->count_width != 4 ||
            !embedded || embedded->action != StructuredAction::embedded || embedded->element != array->element) {
            failure = {code, "FF24 AIType requires one shared inline and out-of-line character group layout"};
            return false;
        }
        const auto &group = *array->element;
        const auto *members = group.child("characters");
        const auto *weights = group.child("distribution");
        if (!members || members->action != StructuredAction::array || members->count_width != 4 || !members->element ||
            members->element->fields.size() != 1 || !typed_slot(&members->element->fields.front(), 66) || !weights ||
            weights->action != StructuredAction::payload || weights->count_width != 4 || !u32(group, "key") ||
            !u32(group, "distribution_count")) {
            failure = {code, "FF24 AIType character group lacks fields required by typed references and audit"};
            return false;
        }
        const auto package_slots = [&](const StructuredField *field, StructuredAction action, std::uint32_t kind) {
            return field && field->action == action && field->element && field->element->fields.size() == 1 &&
                typed_slot(&field->element->fields.front(), kind) && (field->fixed_count || field->count_width == 4);
        };
        const auto suit = output.find("Suit");
        const auto suit_animations = output.find("SuitAnimPackage");
        const auto animations = output.find("AnimPackage");
        if (suit == output.end() || suit_animations == output.end() || animations == output.end() ||
            !inline_slots(suit->second.child("animation_packages"), 87) ||
            !inline_slots(suit->second.child("spaced_effects"), 62) ||
            !typed_slot(suit->second.child("spaced_effect_final"), 62) ||
            !inline_slots(suit_animations->second.child("gestures"), 58) ||
            !package_slots(animations->second.child("animations"), StructuredAction::array, 7) ||
            !inline_slots(animations->second.child("gestures"), 58) ||
            !typed_slot(animations->second.child("field_68"), 127) ||
            !package_slots(animations->second.child("blendspaces"), StructuredAction::array, 116)) {
            failure = {code, "FF24 suit or animation package lacks fields required by typed references"};
            return false;
        }
        const auto *groups = suit_animations->second.child("groups");
        if (!groups || groups->action != StructuredAction::array || !groups->fixed_count || !groups->element ||
            !package_slots(groups->element->child("animations"), StructuredAction::array, 7) ||
            !package_slots(groups->element->child("gestures"), StructuredAction::array, 58) ||
            !typed_slot(groups->element->child("cinematicmotion"), 111)) {
            failure = {code, "FF24 suit package lacks its declared animation or gesture rows"};
            return false;
        }
        const auto animset = output.find("AIAnimSet");
        const auto *mode_payload = animset == output.end() ? nullptr : animset->second.child("mode_payload");
        const auto *states = animset == output.end() ? nullptr : animset->second.child("states");
        const auto array_table = [](const StructuredField *table, StructuredAction action) {
            return table && table->action == action && table->element && table->count_width == 4;
        };
        if (animset == output.end() || !animset->second.root_selector || animset->second.root_selector->width != 4 ||
            !mode_payload || mode_payload->action != StructuredAction::selected_payload ||
            mode_payload->payloads.size() != 2 || !array_table(states, StructuredAction::array) ||
            !std::ranges::all_of(animset_script_string_fields, [&](const auto name) {
            return u32(animset->second, name);
        })) {
            failure = {code, "FF24 animation set lacks its mode, states or declared ScriptString slots"};
            return false;
        }
        const auto *aliases = states->element->child("aliases");
        const auto *member_table = aliases && aliases->element ? aliases->element->child("members") : nullptr;
        if (!array_table(aliases, StructuredAction::array) || !array_table(member_table, StructuredAction::payload)) {
            failure = {code, "FF24 animation set lacks its state and alias tables"};
            return false;
        }
        const auto &member_layout = *member_table->element;
        const auto mask_value = member_layout.constants.find("blend_space_mask");
        const auto target_kind = member_layout.constants.find("blend_space_kind");
        if (!word(member_layout, "key_a") || !word(member_layout, "key_b") || !sized(member_layout, "flags", 1) ||
            mask_value == member_layout.constants.end() || !std::has_single_bit(mask_value->second) ||
            mask_value->second > UINT8_MAX || target_kind == member_layout.constants.end() ||
            target_kind->second >= asset_types.size()) {
            failure = {code, "FF24 animation set lacks fields for its original alias member reference"};
            return false;
        }
        std::size_t plain_payloads = 0, grouped_payloads = 0;
        for (const auto &[tag, branch] : mode_payload->payloads) {
            if (const auto *plain = branch.element->child("animations")) {
                if (array_table(plain, StructuredAction::array) && typed_array(plain, "animation", 7)) {
                    ++plain_payloads;
                }
                continue;
            }
            const auto *payload_groups = branch.element->child("groups");
            const auto *rows =
                payload_groups && payload_groups->element ? payload_groups->element->child("rows") : nullptr;
            const auto *animation_rows = rows && rows->element ? rows->element->child("animations") : nullptr;
            if (payload_groups && payload_groups->action == StructuredAction::inline_array &&
                payload_groups->fixed_count && array_table(rows, StructuredAction::array) && rows->signed_count &&
                array_table(animation_rows, StructuredAction::array) && animation_rows->signed_count &&
                typed_slot(animation_rows->element->child("animation"), 7)) {
                ++grouped_payloads;
            }
        }
        if (plain_payloads != 1 || grouped_payloads != 1) {
            failure = {code, "FF24 animation set requires its two declared animation payload layouts"};
            return false;
        }
        const auto attachment_record = output.find("Attachment");
        if (attachment_record == output.end() || !output.contains("AttachmentTextureFields") ||
            !output.contains("WeaponCurve") || !output.contains("WeaponFourArrays")) {
            failure = {code, "FF24 attachment or shared weapon parameter layout is missing"};
            return false;
        }
        const auto &attachment_layout = attachment_record->second;
        const auto *world_models = attachment_layout.child("world_models");
        const auto *view_models = attachment_layout.child("view_models");
        if (!sized(attachment_layout, "blueprint_selector", 1) ||
            !sized(attachment_layout, "runtime_mode_selector", 1) || !u32(attachment_layout, "mount_name") ||
            !array_table(world_models, StructuredAction::array) || !array_table(view_models, StructuredAction::array) ||
            !typed_array(world_models, "asset", 9) || !typed_array(view_models, "asset", 9) ||
            view_models->count_offset != world_models->count_offset ||
            !typed_array(attachment_layout.child("blueprints"), "asset", 164) ||
            !array_table(attachment_layout.child("blueprints"), StructuredAction::array) ||
            !typed_array(attachment_layout.child("reticles_a"), "reticle", 105) ||
            !typed_array(attachment_layout.child("reticles_b"), "reticle", 105) ||
            !inline_slots(attachment_layout.child("models"), 9) ||
            !inline_slots(attachment_layout.child("attachments"), 60) ||
            !inline_slots(attachment_layout.child("attachments_320"), 60) ||
            !inline_slots(attachment_layout.child("sounds"), 39) ||
            !typed_slot(attachment_layout.child("field_118"), 21) ||
            !typed_slot(attachment_layout.child("field_310"), 21) ||
            !typed_slot(attachment_layout.child("field_978"), 21) ||
            !typed_slot(attachment_layout.child("field_a20"), 115)) {
            failure = {code, "FF24 attachment lacks fields required by the model and reference readers"};
            return false;
        }
        const auto fixed_rows = [](const StructuredField *field, StructuredAction action) {
            return field && field->action == action && field->element && field->fixed_count;
        };
        for (const auto name : {"field_2e0",
                 "field_338",
                 "field_378",
                 "field_390",
                 "field_490",
                 "field_498",
                 "field_4a8",
                 "field_4b0",
                 "field_4c0",
                 "field_4c8",
                 "field_550",
                 "field_558"}) {
            const auto *field = attachment_layout.child(name);
            if (!fixed_rows(field, StructuredAction::array) || *field->fixed_count != 1) {
                failure = {code, std::format("FF24 attachment requires its fixed {} parameter block", name)};
                return false;
            }
        }
        const auto *image_block = attachment_layout.child("field_390")->element->child("images");
        const auto *material_table = attachment_layout.child("material_rows");
        const auto material_record = output.find("WeaponMaterialRow");
        const auto *pairs = attachment_layout.child("material_pairs");
        const auto *pair = pairs && pairs->element ? pairs->element->child("pair") : nullptr;
        const auto *groups_field = attachment_layout.child("attachment_groups");
        const auto *groups_record =
            groups_field && groups_field->element ? groups_field->element->child("groups") : nullptr;
        const auto *group_members =
            groups_record && groups_record->element ? groups_record->element->child("attachments") : nullptr;
        if (!fixed_rows(image_block, StructuredAction::array) || *image_block->fixed_count != 1 ||
            image_block->element != &images->second || !fixed_rows(material_table, StructuredAction::array) ||
            material_record == output.end() || material_table->element != &material_record->second ||
            !fixed_rows(pairs, StructuredAction::inline_array) || !fixed_rows(pair, StructuredAction::array) ||
            *pair->fixed_count != 1 || !fixed_rows(groups_field, StructuredAction::array) ||
            *groups_field->fixed_count != 1 || !fixed_rows(groups_record, StructuredAction::inline_array) ||
            !typed_array(group_members, "asset", 60)) {
            failure = {code, "FF24 attachment lacks its image, material or group records"};
            return false;
        }
        const auto weapon_record = output.find("Weapon");
        if (weapon_record == output.end()) {
            failure = {code, "FF24 weapon layout is missing"};
            return false;
        }
        const auto &weapon_layout = weapon_record->second;
        const auto *definition = weapon_layout.child("definition");
        const auto *variants = weapon_layout.child("variants");
        const auto *blueprints = variants && variants->element ? variants->element->child("blueprints") : nullptr;
        const auto *candidates = weapon_layout.child("candidate_groups");
        const auto *equipment = weapon_layout.child("equipment_groups");
        const auto *category_materials = weapon_layout.child("material_groups");
        const auto *weapon_images = weapon_layout.child("image_descriptor");
        if (!fixed_rows(definition, StructuredAction::array) || *definition->fixed_count != 1 || !variants ||
            variants->action != StructuredAction::embedded || !array_table(blueprints, StructuredAction::array) ||
            !typed_array(blueprints, "blueprint", 163) || !fixed_rows(candidates, StructuredAction::inline_array) ||
            *candidates->fixed_count != 17 || !fixed_rows(equipment, StructuredAction::inline_array) ||
            *equipment->fixed_count != *candidates->fixed_count || equipment->element != candidates->element ||
            !array_table(candidates->element->child("attachments"), StructuredAction::array) ||
            !typed_array(candidates->element->child("attachments"), "asset", 60) ||
            !fixed_rows(category_materials, StructuredAction::inline_array) ||
            *category_materials->fixed_count != *candidates->fixed_count ||
            !word(weapon_layout, "zero_configuration_key") ||
            !typed_slot(weapon_layout.child("alternative_weapon"), 61) ||
            !inline_slots(weapon_layout.child("materials"), 11) || !inline_slots(weapon_layout.child("images"), 21) ||
            !fixed_rows(weapon_images, StructuredAction::array) || *weapon_images->fixed_count != 1 ||
            weapon_images->element != &images->second) {
            failure = {code, "FF24 weapon root lacks layouts required by its configuration and model readers"};
            return false;
        }
        const auto *category_rows = category_materials->element->child("rows");
        if (!array_table(category_rows, StructuredAction::array) ||
            !inline_slots(category_rows->element->child("materials"), 142)) {
            failure = {code, "FF24 weapon category lacks its material rows"};
            return false;
        }
        const auto &weapon_definition = *definition->element;
        const auto *base_models = weapon_definition.child("base_models");
        if (!inline_slots(base_models, 9) || weapon_definition.direct_references.empty()) {
            failure = {code, "FF24 weapon definition lacks its model rows or ordered direct references"};
            return false;
        }
        for (const auto name : {"view_model_index", "world_model_index"}) {
            const auto index = weapon_definition.constants.find(name);
            if (index == weapon_definition.constants.end() || index->second >= *base_models->fixed_count) {
                failure = {code, std::format("FF24 weapon definition has no valid {}", name)};
                return false;
            }
        }
        for (const auto name : {"selector_2b94", "selector_2b95", "selector_2b96"}) {
            if (!sized(weapon_definition, name, 1)) {
                failure = {code, std::format("FF24 weapon definition requires selector {}", name)};
                return false;
            }
        }
        for (const auto [name, kind] :
            std::initializer_list<std::pair<std::string_view, std::uint32_t>>{{"other_models", 9},
                {"animation_packages", 92},
                {"animations", 7},
                {"models_590", 9},
                {"gestures", 58},
                {"gestures_2d28", 58},
                {"gestures_2d40", 58},
                {"gestures_2d60", 58},
                {"gestures_2d78", 58}}) {
            if (!inline_slots(weapon_definition.child(name), kind)) {
                failure = {code, std::format("FF24 weapon definition requires reference rows {}", name)};
                return false;
            }
        }
        for (const auto [name, kind] :
            std::initializer_list<std::pair<std::string_view, std::uint32_t>>{{"field_9a0", 60},
                {"field_c40", 7},
                {"field_1b28", 9},
                {"field_2c30", 9},
                {"field_2e08", 9},
                {"field_4040", 115}}) {
            if (!typed_slot(weapon_definition.child(name), kind)) {
                failure = {code, std::format("FF24 weapon definition requires typed slot {}", name)};
                return false;
            }
        }
        const auto *effects = weapon_definition.child("field_378");
        const auto *weapon_materials = weapon_definition.child("material_rows");
        const auto *weapon_pairs = weapon_definition.child("material_pairs");
        const auto *material_pointers = weapon_definition.child("material_pointers");
        const auto *material_pointer =
            material_pointers && material_pointers->element ? material_pointers->element->child("row") : nullptr;
        if (!fixed_rows(effects, StructuredAction::array) || effects->element->fields.size() != 1 ||
            !typed_slot(&effects->element->fields.front(), 62) ||
            !fixed_rows(weapon_materials, StructuredAction::array) ||
            weapon_materials->element != &material_record->second ||
            !fixed_rows(weapon_pairs, StructuredAction::inline_array) ||
            !inline_slots(weapon_pairs->element->child("materials"), 142) ||
            !array_table(material_pointers, StructuredAction::array) ||
            !fixed_rows(material_pointer, StructuredAction::array) ||
            material_pointer->element != &material_record->second) {
            failure = {code, "FF24 weapon definition lacks effect and material records"};
            return false;
        }
        for (const auto [name, kind] : std::initializer_list<std::pair<std::string_view, std::uint32_t>>{
                 {"animation_overrides", 92}, {"sound_overrides", 93}, {"effect_overrides", 94}}) {
            const auto *overrides = weapon_definition.child(name);
            if (!array_table(overrides, StructuredAction::array) ||
                !inline_slots(overrides->element->child("packages"), kind)) {
                failure = {code, std::format("FF24 weapon definition lacks override table {}", name)};
                return false;
            }
        }
        const auto *packages = weapon_definition.child("package_groups");
        const auto *last_group = weapon_definition.child("last_package_group");
        const auto *package_pair = packages && packages->element ? packages->element->child("pair") : nullptr;
        if (!fixed_rows(packages, StructuredAction::inline_array) || !last_group ||
            last_group->action != StructuredAction::embedded || !package_pair ||
            package_pair->action != StructuredAction::embedded || package_pair->element != last_group->element ||
            !inline_slots(last_group->element->child("packages"), 92)) {
            failure = {code, "FF24 weapon definition lacks its original animation packages"};
            return false;
        }
        const auto class_layout = output.find("AnimClass");
        const auto player = output.find("PlayerAnim");
        const auto *descriptor = class_layout == output.end() ? nullptr : class_layout->second.child("descriptor");
        const auto scalar = [](const StructuredRecord &record, std::string_view name, std::size_t width) {
            const auto found = record.layout.fields.find(name);
            return found != record.layout.fields.end() && !found->second.padding && found->second.width == width;
        };
        const auto rows_of = [](const StructuredField *field, StructuredAction action, std::size_t count_width) {
            return field && field->action == action && field->element && !field->fixed_count &&
                field->count_width == count_width && field->count_factors.empty() && !field->count_if_nonzero &&
                field->alternatives.empty() && !field->recursive;
        };
        const auto token_rows = [&](const StructuredField *field, StructuredAction action, std::size_t count_width) {
            return rows_of(field, action, count_width) && scalar(*field->element, "label", 4);
        };
        if (!descriptor || descriptor->action != StructuredAction::array || !descriptor->element ||
            descriptor->fixed_count != 1 || !scalar(class_layout->second, "class_label", 4) ||
            !scalar(class_layout->second, "count_a", 2) || !scalar(class_layout->second, "count_b", 2) ||
            !scalar(*descriptor->element, "descriptor_label", 4)) {
            failure = {code, "FF24 AnimClass lacks its descriptor and label fields"};
            return false;
        }
        for (const auto name : {"tokens_a_0", "tokens_a_1", "tokens_a_2", "tokens_b_0", "tokens_b_1"}) {
            if (!token_rows(class_layout->second.child(name), StructuredAction::array, 2)) {
                failure = {code, std::format("FF24 AnimClass lacks token array {}", name)};
                return false;
            }
        }
        const auto *class_states = descriptor->element->child("states");
        const auto *class_aliases = descriptor->element->child("aliases");
        for (const auto *rows : {class_states, class_aliases}) {
            if (!rows_of(rows, StructuredAction::array, 2) || !scalar(*rows->element, "label_0", 4) ||
                !scalar(*rows->element, "label_1", 4)) {
                failure = {code, "FF24 AnimClass lacks its state or alias label fields"};
                return false;
            }
        }
        if (!token_rows(class_states->element->child("entries"), StructuredAction::array, 1) ||
            !token_rows(class_states->element->child("conditions"), StructuredAction::array, 1) ||
            !token_rows(class_aliases->element->child("entries"), StructuredAction::payload, 4) ||
            !typed_array(class_layout->second.child("conditional_vfx"), "asset", 62) || player == output.end() ||
            !typed_array(player->second.child("animations"), "field_00", 7)) {
            failure = {code, "FF24 animation configuration lacks its typed token or asset rows"};
            return false;
        }
        const auto effect_zone = output.find("EffectMapZone");
        const auto runtime = output.find("WorldEffectRuntime");
        const auto *effect_block = effect_zone == output.end() ? nullptr : effect_zone->second.child("runtime");
        if (runtime == output.end() || !effect_block || effect_block->action != StructuredAction::embedded ||
            effect_block->element != &runtime->second) {
            failure = {code, "FF24 effect zone requires the shared world effect runtime record"};
            return false;
        }
        const auto streaming = output.find("StreamingInfo");
        const auto world_dual = output.find("WorldDualData");
        const auto *directory = streaming == output.end() ? nullptr : streaming->second.child("directory");
        const auto *partitions =
            directory && directory->element ? directory->element->child("transient_files") : nullptr;
        const auto *name = partitions && partitions->element ? partitions->element->child("name") : nullptr;
        if (!directory || directory->action != StructuredAction::array || directory->fixed_count != 1 ||
            !rows_of(partitions, StructuredAction::array, 4) || !name || name->action != StructuredAction::cstring ||
            !scalar(*partitions->element, "key", 8) || world_dual == output.end() || world_dual->second.root ||
            world_dual->second.count_parent || depths.at(&world_dual->second).needs_root_selector) {
            failure = {code, "FF24 StreamingInfo lacks its partition files or the shared World data record"};
            return false;
        }
        const auto reference = output.find("DataReference");
        const auto streamed = output.find("StreamedPayload40");
        const auto *data_payload = reference == output.end() ? nullptr : reference->second.child("payload");
        const auto *stream_payload = streamed == output.end() ? nullptr : streamed->second.child("payload");
        if (!data_payload || data_payload->action != StructuredAction::data_reference || reference->second.root ||
            reference->second.count_parent || depths.at(&reference->second).needs_root_selector || !stream_payload ||
            stream_payload->action != StructuredAction::streamed_payload || streamed->second.root ||
            streamed->second.count_parent) {
            failure = {code, "FF24 terrain and World require the two shared data storage records"};
            return false;
        }
        if (!water_projections(output)) {
            failure = {code, "FF24 water records lack their original scene input fields"};
            return false;
        }
        const auto collision = output.find("CollisionMap");
        const auto collision_fields = output.find("WorldCollisionFields");
        const auto *objects = collision == output.end() ? nullptr : collision->second.child("collision_objects");
        const auto *collision_block = collision == output.end() ? nullptr : collision->second.child("collision");
        if (!rows_of(objects, StructuredAction::array, 1) ||
            !scalar(*objects->element, "directional_light_selector", 1) || collision_fields == output.end() ||
            collision_fields->second.root || collision_fields->second.count_parent || !collision_block ||
            collision_block->action != StructuredAction::embedded ||
            collision_block->element != &collision_fields->second) {
            failure = {code, "FF24 CollisionMap lacks its shared collision or directional light selections"};
            return false;
        }
        const auto common = output.find("CommonMap");
        const auto packed = output.find("PackedDataReference");
        const auto *packed_block = common == output.end() ? nullptr : common->second.child("packed_data");
        const auto *primary = common == output.end() ? nullptr : common->second.child("light_records_0");
        const auto *secondary = common == output.end() ? nullptr : common->second.child("light_records_1");
        const auto *ids = common == output.end() ? nullptr : common->second.child("light_record_ids");
        if (packed == output.end() || packed->second.root || packed->second.count_parent || !packed_block ||
            packed_block->action != StructuredAction::embedded || packed_block->element != &packed->second ||
            !rows_of(primary, StructuredAction::array, 4) || !rows_of(secondary, StructuredAction::array, 4) ||
            primary->element != secondary->element || primary->count_offset != secondary->count_offset ||
            !rows_of(ids, StructuredAction::array, 4) || ids->count_offset != primary->count_offset ||
            !scalar(*ids->element, "id", 2)) {
            failure = {code, "FF24 CommonMap lacks its shared light records, identifiers or packed data"};
            return false;
        }
        const auto embedded_common = [&](const char *name, const char *type) -> const StructuredRecord * {
            const auto *field = common->second.child(name);
            const auto found = output.find(type);
            if (!field || field->action != StructuredAction::embedded || found == output.end() ||
                field->element != &found->second) {
                return nullptr;
            }
            return field->element;
        };
        const auto *arrays = embedded_common("light_arrays", "CommonMapLightArrays");
        const auto *controls = embedded_common("keys", "CommonMapKeyArrays");
        const auto *control_groups = controls ? controls->child("rows") : nullptr;
        const auto *blocks = packed->second.child("records");
        const auto fixed_stride = [](const StructuredField *field, std::size_t stride, std::size_t width) {
            return field && field->action == StructuredAction::array && field->stride == stride &&
                field->count_width == width && !field->fixed_count && field->count_factors.empty();
        };
        if (!arrays || !fixed_stride(arrays->child("array_30"), 24, 4) || !fixed_stride(blocks, 16, 4) || !controls ||
            !fixed_stride(controls->child("keys"), 8, 2) || !rows_of(control_groups, StructuredAction::array, 4) ||
            !fixed_stride(control_groups->element->child("rows"), 12, 2)) {
            failure = {code, "FF24 CommonMap lacks its packed light references, bounds or control rows"};
            return false;
        }
        const auto &light = *primary->element;
        for (const auto name : {"kind", "shadow_request", "profile_flag", "volume_scattering"}) {
            if (!scalar(light, name, 1)) {
                failure = {code, "FF24 CommonMap lacks its light selectors"};
                return false;
            }
        }
        for (const auto name : {"intensity",
                 "radius",
                 "width",
                 "outer_cosine",
                 "inner_cosine",
                 "exposure_weight",
                 "near_cosine",
                 "fade_start",
                 "fade_length",
                 "shadow_near",
                 "shadow_filter",
                 "shadow_wide_filter",
                 "shadow_bias",
                 "flags"}) {
            if (!scalar(light, name, 4)) {
                failure = {code, "FF24 CommonMap lacks its light scalars"};
                return false;
            }
        }
        for (const auto name : {"linear_rgb", "direction", "shadow_up", "position", "segment"}) {
            if (!scalar(light, name, 12)) {
                failure = {code, "FF24 CommonMap lacks its light vectors"};
                return false;
            }
        }
        const auto *light_definition = light.child("definition");
        if (!scalar(light, "state_index", 2) || !scalar(light, "state_guard", 1) ||
            !scalar(light, "fade_fraction", 4) || !light_definition ||
            light_definition->action != StructuredAction::asset || light_definition->kind != 53) {
            failure = {code, "FF24 CommonMap lacks its light profile bindings"};
            return false;
        }
        const auto graphics_zone = output.find("GraphicsZone");
        const auto shadow_tree = output.find("GraphicsZoneShadowTree");
        const auto *shadow_slot =
            graphics_zone == output.end() ? nullptr : graphics_zone->second.child("compressed_sun_shadow");
        if (!shadow_slot || shadow_slot->action != StructuredAction::array || shadow_slot->fixed_count != 1 ||
            !shadow_slot->element || shadow_tree == output.end() ||
            !scalar(shadow_tree->second, "serialized_size", 4) || !scalar(shadow_tree->second, "layout", 4)) {
            failure = {code, "FF24 graphics zone lacks its compressed sun shadow record or tree header"};
            return false;
        }
        const auto &shadow = *shadow_slot->element;
        const auto *shadow_indices = shadow.child("root_indices");
        const auto *shadow_offsets = shadow.child("root_offsets");
        const auto *payload = shadow.child("payload");
        const auto encoding_shift = shadow.constants.find("tree_encoding_shift");
        if (!rows_of(shadow_indices, StructuredAction::array, 2) ||
            !rows_of(shadow_offsets, StructuredAction::array, 2) ||
            shadow_indices->count_offset != shadow_offsets->count_offset ||
            !scalar(*shadow_indices->element, "index", 4) || !scalar(*shadow_offsets->element, "offset", 4) ||
            !payload || payload->action != StructuredAction::array || payload->stride != 1 || payload->fixed_count ||
            payload->count_width != 4 || !scalar(shadow, "streaming_key", 2) || !scalar(shadow, "candidate", 1) ||
            !shadow.constants.contains("root_index_mask") || !shadow.constants.contains("tree_extent_mask") ||
            encoding_shift == shadow.constants.end() || encoding_shift->second >= 32) {
            failure = {code, "FF24 graphics zone lacks its shadow byte ranges or root slots"};
            return false;
        }
        const auto *zone_group = graphics_zone->second.child("geometry_group");
        if (!zone_group || zone_group->action != StructuredAction::embedded || !zone_group->element) {
            failure = {code, "FF24 graphics zone lacks its geometry group"};
            return false;
        }
        for (const auto name : {"legacy", "neural"}) {
            const auto *input = zone_group->element->child(name);
            if (!input || input->action != StructuredAction::array || input->fixed_count != 1 || !input->element) {
                failure = {code, "FF24 graphics zone lacks its geometry binding"};
                return false;
            }
        }
        const auto &zone = graphics_zone->second;
        const auto fixed_record = [](const StructuredRecord &owner, std::string_view name) {
            const auto *child = owner.child(name);
            return child && child->action == StructuredAction::array && child->fixed_count == 1 ? child->element
                                                                                                : nullptr;
        };
        const auto *legacy = fixed_record(*zone_group->element, "legacy");
        const auto *neural = fixed_record(*zone_group->element, "neural");
        const auto *probe_sources = fixed_record(zone, "data_refs");
        const auto *probe_descriptors = probe_sources ? probe_sources->child("rows") : nullptr;
        const auto *probe_images = probe_sources ? probe_sources->child("data_refs") : nullptr;
        if (!scalar(zone, "world_identity", 4) || !scalar(zone, "partition_index", 4) || !legacy ||
            !scalar(*legacy, "available", 1) || !legacy->child("array_60") || !neural ||
            !scalar(*neural, "available", 1) || !neural->child("rows") ||
            !rows_of(probe_descriptors, StructuredAction::array, 2) ||
            !rows_of(probe_images, StructuredAction::array, 4) ||
            probe_descriptors->element->name != "WorldReflectionProbeDescriptor" ||
            probe_images->element->name != "GraphicsZoneDataRefRow") {
            failure = {code, "FF24 graphics zone lacks its identity, geometry or reflection probe source fields"};
            return false;
        }
        const auto &probe = *probe_descriptors->element;
        const auto fields_have_widths = [&](const StructuredRecord &record,
                                            std::initializer_list<iw_fastfile::RecordLayoutReader::Width> fields) {
            return std::ranges::all_of(fields, [&](const auto &field) {
                return scalar(record, field.first, field.second);
            });
        };
        const auto &neural_slots = *neural->child("rows");
        const auto *neural_state = neural_slots.element ? fixed_record(*neural_slots.element, "payload") : nullptr;
        const auto *state_data = neural_state ? neural_state->child("data") : nullptr;
        const auto *state_ranges = state_data && state_data->element ? state_data->element->child("meshlets") : nullptr;
        const auto *state_payload = state_data && state_data->element ? state_data->element->child("payload") : nullptr;
        if (!sized(*neural, "authored_point", 12) || neural_slots.count_width != 4 || !neural_state ||
            !neural_state->constants.contains("readable_gpu_descriptors") ||
            !neural_state->constants.at("readable_gpu_descriptors") ||
            neural_state->constants.at("readable_gpu_descriptors") > 128 ||
            !fields_have_widths(*neural_state,
                {{"probe_dimension_x", 4},
                    {"probe_dimension_y", 4},
                    {"probe_dimension_z", 4},
                    {"cell_shift", 4},
                    {"cb4_reg4_x", 4}}) ||
            !state_ranges || !state_ranges->element ||
            !fields_have_widths(
                *state_ranges->element, {{"word_00", 4}, {"word_04", 4}, {"word_08", 4}, {"word_0c", 4}}) ||
            !state_payload || !neural_state->child("rows") || !probe_sources->child("indices")) {
            failure = {code, "FF24 graphics zone lacks its neural grid ranges or probe index layout"};
            return false;
        }
        if (!fields_have_widths(probe,
                {{"origin", 12},
                    {"probe_index", 2},
                    {"priority", 1},
                    {"flags", 1},
                    {"orientation", 16},
                    {"center", 12},
                    {"axes", 36},
                    {"half_extent", 12},
                    {"negative_fade", 12},
                    {"positive_fade", 12},
                    {"parallax_planes", 96},
                    {"radiance", 4}}) ||
            !probe.constants.contains("disable_mask") || !probe.constants.contains("bypass_parallax_mask") ||
            !probe.constants.contains("directional_fade_mask") ||
            !probe.constants.contains("unbounded_irradiance_mask")) {
            failure = {code, "FF24 reflection probe lacks its descriptor coordinates or flags"};
            return false;
        }
        const auto &probe_image = *probe_images->element;
        const auto *probe_data = probe_image.child("data_ref");
        if (!scalar(probe_image, "image_byte_count", 4) || !probe_data ||
            probe_data->action != StructuredAction::embedded || probe_data->element != &reference->second) {
            failure = {code, "FF24 reflection probe lacks its original image data record"};
            return false;
        }
        for (const auto name : {"expected_payload_bytes", "width", "height", "mip_count", "format"}) {
            const auto value = probe_image.constants.find(name);
            if (value == probe_image.constants.end() || !value->second || value->second > UINT32_MAX) {
                failure = {code, "FF24 reflection probe lacks its original image footprint"};
                return false;
            }
        }
        const auto *atlas = fixed_record(zone, "blob_table");
        const auto *layers = atlas ? atlas->child("layers") : nullptr;
        const auto *baked = fixed_record(*zone_group->element, "blob_group");
        const auto *zone_arrays = zone.child("geometry_arrays");
        const auto texture = output.find("GraphicsZoneBlob40");
        if (!layers || layers->action != StructuredAction::inline_array || !layers->fixed_count || !layers->element ||
            !baked || !zone_arrays || zone_arrays->action != StructuredAction::embedded ||
            !zone_arrays->element->child("array_10") || texture == output.end() ||
            !fields_have_widths(texture->second,
                {{"format", 1},
                    {"flags", 4},
                    {"byte_count", 4},
                    {"width", 2},
                    {"height", 2},
                    {"depth", 2},
                    {"layers", 2},
                    {"mip_count", 1}})) {
            failure = {code, "FF24 graphics zone lacks its lightmap or baked texture inputs"};
            return false;
        }
        const auto cluster = output.find("PackedTriangleCluster");
        const auto lookup = output.find("PackedTriangleLookup");
        const auto *cluster_rows = zone_arrays->element->child("array_20");
        const auto *lookup_rows = zone_arrays->element->child("array_18");
        if (cluster == output.end() || lookup == output.end() ||
            !fields_have_widths(
                cluster->second, {{"first_lookup", 4}, {"local_vertices", 1}, {"faces", 1}, {"packed_offset", 4}}) ||
            !fields_have_widths(lookup->second, {{"vertex", 2}}) ||
            !rows_of(cluster_rows, StructuredAction::array, 4) || cluster_rows->element != &cluster->second ||
            !rows_of(lookup_rows, StructuredAction::array, 4) || lookup_rows->element != &lookup->second) {
            failure = {code, "FF24 graphics zone and XSurf lack shared triangle cluster and lookup rows"};
            return false;
        }
        for (const auto &[record, name] : {std::pair{layers->element, "weight"},
                 std::pair{layers->element, "lighting"},
                 std::pair{layers->element, "direction"},
                 std::pair{baked, "lighting"},
                 std::pair{baked, "high_bands"}}) {
            const auto *member = record->child(name);
            if (!member || member->action != StructuredAction::embedded || member->element != &texture->second) {
                failure = {code, "FF24 graphics zone lacks a named lightmap texture layer"};
                return false;
            }
        }
        const auto *texture_payload = texture->second.child("payload");
        const auto *locations = baked->child("locations");
        const auto *transforms = baked->child("transforms");
        const auto *decals = fixed_record(zone, "array_90");
        const auto *decal_rows = decals ? decals->child("array_38") : nullptr;
        if (!texture_payload || texture_payload->action != StructuredAction::array || texture_payload->stride != 1 ||
            !rows_of(locations, StructuredAction::array, 4) || !rows_of(transforms, StructuredAction::array, 4) ||
            locations->count_offset != transforms->count_offset ||
            !fields_have_widths(
                *locations->element, {{"scale", 12}, {"cell_counts", 3}, {"active", 1}, {"first_sample", 12}}) ||
            !fields_have_widths(*transforms->element, {{"rows", 48}, {"tail", 16}}) ||
            !rows_of(decal_rows, StructuredAction::array, 4) ||
            !fields_have_widths(*decal_rows->element,
                {{"center", 12},
                    {"rotation", 4},
                    {"extent", 4},
                    {"mask", 4},
                    {"uv", 12},
                    {"assignment", 4},
                    {"flags", 4},
                    {"distance", 4}})) {
            failure = {code, "FF24 graphics zone lacks its baked samples or decal projections"};
            return false;
        }

        const auto graphics_map = output.find("GraphicsMap");
        if (graphics_map == output.end() ||
            !fields_have_widths(graphics_map->second,
                {{"registered_asset_key", 8},
                    {"zone_count", 4},
                    {"directional_light_count", 4},
                    {"baked_light_scale", 4},
                    {"transient_zone_identity", 4}})) {
            failure = {code, "FF24 graphics map lacks its identity or partition and light counts"};
            return false;
        }
        const auto &map = graphics_map->second;
        const auto embedded_record = [](const StructuredRecord &owner, std::string_view name) {
            const auto *child = owner.child(name);
            return child && child->action == StructuredAction::embedded ? child->element : nullptr;
        };
        const auto *zones = map.child("zones");
        const auto *map_shadow = embedded_record(map, "compressed_sun_shadow");
        const auto *map_shadow_payload = map_shadow ? map_shadow->child("payload") : nullptr;
        if (!zones || zones->action != StructuredAction::inline_array || !zones->fixed_count || !zones->element ||
            !typed_slot(zones->element->child("asset"), 51) || !typed_slot(map.child("water_system"), 148) ||
            !typed_slot(map.child("image_1538"), 21) || !map_shadow_payload ||
            map_shadow_payload->action != StructuredAction::array || map_shadow_payload->stride != 1 ||
            map_shadow_payload->count_width != 4 ||
            !fields_have_widths(*map_shadow,
                {{"depth_axis", 12},
                    {"resolution", 4},
                    {"texel_span", 4},
                    {"offset_u", 4},
                    {"offset_v", 4},
                    {"flags", 1}}) ||
            !map_shadow->constants.contains("enabled_mask") || !map_shadow->constants.contains("streaming_mask")) {
            failure = {code, "FF24 graphics map lacks its partition and water slots or sun shadow header"};
            return false;
        }

        const auto *environment = embedded_record(map, "environment_images");
        const auto *fallback_probe = environment ? embedded_record(*environment, "fallback_probe") : nullptr;
        const auto *fallback_variants = map.child("probe_variants");
        const auto *cells = map.child("environment_cells");
        const auto *weather = map.child("array_8b0");
        if (!rows_of(fallback_variants, StructuredAction::array, 4) || fallback_variants->element != fallback_probe ||
            !scalar(*fallback_probe, "words", 58) || !rows_of(cells, StructuredAction::array, 4) ||
            !fields_have_widths(*cells->element, {{"center", 12}, {"half_extent", 12}}) ||
            !cells->element->child("array_28") || cells->element->child("array_28")->count_width != 4 ||
            !rows_of(weather, StructuredAction::array, 4) || !typed_slot(weather->element->child("image"), 21) ||
            !fields_have_widths(*weather->element, {{"half_extent", 12}, {"projection", 64}})) {
            failure = {code, "FF24 graphics map lacks its fallback probes and weather projections"};
            return false;
        }
        for (const auto field : {"image_0", "image_8", "image_10", "image_18", "image_188", "image_190"}) {
            if (!typed_slot(environment->child(field), 21)) {
                failure = {code, "FF24 graphics map lacks a direct sky image slot"};
                return false;
            }
        }
        if (!fields_have_widths(*environment,
                {{"sky_minimum_xy", 8},
                    {"sky_maximum_xy", 8},
                    {"sky_coefficient_bias", 12},
                    {"sky_coefficient_scale", 12},
                    {"sky_column_height_ranges", 16},
                    {"sky_basis_uv", 16},
                    {"sky_height_uv", 16},
                    {"sky_depth_uv", 8},
                    {"sky_basis_bias", 32},
                    {"sky_lighting_colors", 44},
                    {"sky_block_cell_scale", 8},
                    {"sky_block_indirection_scale", 8},
                    {"sky_block_enable", 4},
                    {"sky_block_atlas_inv_extent", 8},
                    {"sky_block_secondary_distance", 8},
                    {"sky_boundary_coefficients", 32}})) {
            failure = {code, "FF24 graphics map lacks its sky projection data"};
            return false;
        }
        const auto *reflection = embedded_record(map, "reflection_probes");
        const auto *map_probe_rows = reflection ? reflection->child("probes") : nullptr;
        const auto *map_probe_images = reflection ? reflection->child("images_a") : nullptr;
        const auto *map_probe_images_b = reflection ? reflection->child("images_b") : nullptr;
        const auto *map_probe_routes = reflection ? reflection->child("routes") : nullptr;
        const auto *map_probe_desc = reflection ? reflection->child("descriptors") : nullptr;
        const auto *map_probe_coefficients = reflection ? reflection->child("array_78") : nullptr;
        const auto *route_pairs =
            map_probe_routes && map_probe_routes->element ? map_probe_routes->element->child("entries") : nullptr;
        if (!reflection || !scalar(*reflection, "partitioned", 1) ||
            !rows_of(map_probe_rows, StructuredAction::array, 4) ||
            !fields_have_widths(*map_probe_rows->element, {{"image_route", 4}, {"multiplier_row", 2}}) ||
            !map_probe_rows->element->constants.contains("world_image_route") ||
            !map_probe_rows->element->constants.contains("image_route_shift") ||
            map_probe_rows->element->constants.at("image_route_shift") >= 32 ||
            !rows_of(map_probe_images, StructuredAction::array, 4) ||
            !typed_slot(map_probe_images->element->child("image"), 21) ||
            !rows_of(map_probe_images_b, StructuredAction::array, 4) ||
            !typed_slot(map_probe_images_b->element->child("image"), 21) || !map_probe_coefficients ||
            map_probe_coefficients->action != StructuredAction::array ||
            map_probe_coefficients->count_terms.size() != 2 || !map_probe_coefficients->count_terms[1].literal ||
            !rows_of(map_probe_routes, StructuredAction::array, 4) ||
            !rows_of(route_pairs, StructuredAction::array, 2) ||
            !fields_have_widths(*route_pairs->element, {{"partition", 2}, {"descriptor", 2}}) ||
            !rows_of(map_probe_desc, StructuredAction::array, 4) || map_probe_desc->element != &probe) {
            failure = {code, "FF24 graphics map lacks its reflection probe tables or image routes"};
            return false;
        }

        const auto *map_geometry = embedded_record(map, "geometry");
        const auto *map_surfaces = map_geometry ? map_geometry->child("surfaces") : nullptr;
        const auto *map_draws = map_geometry ? map_geometry->child("draws") : nullptr;
        const auto *map_materials = map_geometry ? map_geometry->child("material_table") : nullptr;
        if (!rows_of(map_surfaces, StructuredAction::array, 4) ||
            !fields_have_widths(*map_surfaces->element,
                {{"first_lookup", 4},
                    {"first_table", 4},
                    {"draw_index", 4},
                    {"material_index", 4},
                    {"face_count", 2},
                    {"table_count", 2},
                    {"vertex_count", 2},
                    {"first_packed", 4}}) ||
            !rows_of(map_draws, StructuredAction::array, 4) ||
            !fields_have_widths(*map_draws->element,
                {{"zone", 4},
                    {"stream_source", 4},
                    {"lightmap_layer", 4},
                    {"layer_count", 4},
                    {"vertex_count", 4},
                    {"position_bias", 12},
                    {"position_scale", 4},
                    {"position_offset", 4},
                    {"tangent_offset", 4},
                    {"lightmap_offset", 4},
                    {"colour_offset", 4},
                    {"uv_offset", 4},
                    {"normal1_offset", 4},
                    {"normal2_offset", 4},
                    {"half2_offset", 4}}) ||
            !map_draws->element->constants.contains("file_stream_source") ||
            map_draws->element->constants.at("file_stream_source") > UINT32_MAX ||
            !rows_of(map_materials, StructuredAction::array, 4) ||
            !typed_slot(map_materials->element->child("asset"), 11)) {
            failure = {code, "FF24 graphics map lacks its draw, surface or material rows"};
            return false;
        }
        const auto *placements = embedded_record(map, "placements");
        for (const auto name :
            {"ModelPackedData", "ModelAuxiliaryData", "ModelImageRecord", "ModelMaterialRows", "ModelTerminalData"}) {
            const auto record = output.find(name);
            if (record == output.end() || !record->second.constants.contains("alignment") ||
                !std::has_single_bit(record->second.constants.at("alignment")) ||
                record->second.constants.at("alignment") > 4096 || !record->second.constants.contains("presence") ||
                record->second.constants.at("presence") > 1) {
                failure = {code, std::format("FF24 model child {} has no compatible reference declaration", name)};
                return false;
            }
        }
        const auto &model_images = output.at("ModelImageRecord");
        const auto *model_materials = output.at("ModelMaterialRows").child("rows");
        if (!typed_slot(model_images.child("image"), 21) || !rows_of(model_materials, StructuredAction::array, 4) ||
            !typed_slot(model_materials->element->child("material"), 11) ||
            !typed_slot(model_materials->element->child("decal_mask"), 132)) {
            failure = {code, "FF24 model image and material records require their typed reference rows"};
            return false;
        }
        const auto *models = placements ? placements->child("model_rows") : nullptr;
        const auto *collections = placements ? placements->child("array_68") : nullptr;
        const auto *selections = placements ? placements->child("array_98") : nullptr;
        const auto *poses = placements ? placements->child("array_a8") : nullptr;
        const auto counted_array = [](const StructuredField *field) {
            return field && field->action == StructuredAction::array && field->count_width == 4 && !field->fixed_count;
        };
        const auto *map_decals = embedded_record(map, "decal_inputs");
        const auto *decal_materials = map_decals ? map_decals->child("materials") : nullptr;
        const auto *decal_masks = map_decals ? map_decals->child("masks") : nullptr;
        if (!rows_of(models, StructuredAction::array, 4) || !typed_slot(models->element->child("model"), 9) ||
            !rows_of(collections, StructuredAction::array, 4) ||
            !fields_have_widths(*collections->element,
                {{"first_instance", 4}, {"instance_count", 4}, {"model_index", 2}, {"flags", 1}}) ||
            !rows_of(selections, StructuredAction::array, 4) ||
            !fields_have_widths(*selections->element, {{"sample_index", 4}, {"partition_word", 4}}) ||
            !selections->element->constants.contains("partition_shift") ||
            selections->element->constants.at("partition_shift") >= 32 || !rows_of(poses, StructuredAction::array, 4) ||
            !fields_have_widths(*poses->element, {{"position", 12}, {"quaternion", 8}, {"scale", 2}}) ||
            !poses->element->constants.contains("position_divisor") ||
            !poses->element->constants.at("position_divisor") ||
            poses->element->constants.at("position_divisor") > UINT32_MAX ||
            !counted_array(placements->child("array_50")) || placements->child("array_50")->stride < 4 ||
            !counted_array(placements->child("array_c8")) || !rows_of(decal_materials, StructuredAction::array, 4) ||
            !typed_slot(decal_materials->element->child("asset"), 11) ||
            !rows_of(decal_masks, StructuredAction::array, 4) ||
            !typed_slot(decal_masks->element->child("asset"), 132)) {
            failure = {code, "FF24 graphics map lacks its model placement and decal source tables"};
            return false;
        }
        const auto entities = output.find("MapEntities");
        if (entities == output.end()) {
            failure = {code, "FF24 map entities layout is missing"};
            return false;
        }
        const auto &entity_layout = entities->second;
        const auto *optical_profiles = entity_layout.child("optical_profile_rows");
        const auto *optical_tiles = entity_layout.child("optical_tile_rows");
        const auto *visibility_slots = entity_layout.child("water_visibility");
        const auto *visibility_selectors = entity_layout.child("water_visibility_selectors");
        if (!rows_of(optical_profiles, StructuredAction::array, 4) ||
            !rows_of(optical_tiles, StructuredAction::array, 4) ||
            !rows_of(visibility_slots, StructuredAction::array, 4) ||
            !typed_slot(visibility_slots->element->child("asset"), 159) || !counted_array(visibility_selectors) ||
            visibility_selectors->stride < 4 || visibility_selectors->count_offset != optical_profiles->count_offset) {
            failure = {code, "FF24 map entities lack their water profile, tile selection or image binding arrays"};
            return false;
        }
        const auto &optical = *optical_profiles->element;
        const auto &tile_selection = *optical_tiles->element;
        const auto *waves = optical.child("waves");
        const auto *layers_field = optical.child("surface_layers");
        const auto *tile_profiles = tile_selection.child("profiles");
        if (!fixed_rows(waves, StructuredAction::inline_array) ||
            !fixed_rows(layers_field, StructuredAction::inline_array) || *layers_field->fixed_count != 4 ||
            !fixed_rows(tile_profiles, StructuredAction::inline_array) ||
            !fields_have_widths(*waves->element,
                {{"wave_number", 4},
                    {"amplitude", 4},
                    {"angular_speed", 4},
                    {"horizontal_strength", 4},
                    {"direction", 8},
                    {"phase", 4}}) ||
            !fields_have_widths(*layers_field->element, {{"value", 4}, {"alpha", 8}}) ||
            !scalar(tile_selection, "layer_count", 4) || !tile_selection.constants.contains("profile_mask") ||
            !scalar(*tile_profiles->element, "profile", 4) ||
            !fields_have_widths(optical,
                {{"surface_flags", 4},
                    {"wave_count", 4},
                    {"surface_color", 12},
                    {"reflectance", 4},
                    {"smoothness", 4},
                    {"phase", 4},
                    {"scattering", 12},
                    {"absorption", 12},
                    {"thin_film", 8},
                    {"vertical_depth_scale", 4},
                    {"smoothness_curve", 16},
                    {"normal_frequency", 4},
                    {"normal_uv_scale", 8},
                    {"normal_velocity", 8},
                    {"normal_speed", 4},
                    {"normal_cell_frequency", 4},
                    {"normal_cell_scale", 4},
                    {"normal_mip_floor", 4},
                    {"local_depth_coverage", 8},
                    {"wave_foam_response", 8},
                    {"crest_widths", 8},
                    {"local_texture_coverage", 8},
                    {"foam_color", 12},
                    {"foam_reflectance", 4},
                    {"foam_smoothness", 4},
                    {"foam_texture_row", 4},
                    {"detail_coverage", 4},
                    {"detail_edge", 8},
                    {"motion_coord_offset", 4},
                    {"motion_direction", 4},
                    {"motion_mask_frequency_x", 4},
                    {"motion_mask_frequency_y", 4},
                    {"motion_phase_variation", 4},
                    {"motion_tile_flow", 4},
                    {"motion_phase_speed", 4},
                    {"motion_phase_period", 4},
                    {"motion_phase_frequency", 4},
                    {"motion_mask_scale_bias", 8},
                    {"motion_drive_scale_bias", 8},
                    {"detail_uv_scale", 8},
                    {"coverage_remap_width", 4},
                    {"projected_frequency", 4}})) {
            failure = {code, "FF24 map entities lack their optical profile values or nested rows"};
            return false;
        }
        for (const auto mask : {"textured_mask",
                 "projected_mask",
                 "inverse_wave_mask",
                 "animation_mask",
                 "detail_mask",
                 "coverage_remap_mask"}) {
            if (!optical.constants.contains(mask)) {
                failure = {code, std::format("FF24 water profile lacks selector {}", mask)};
                return false;
            }
        }
        const auto decal_definition = output.find("DecalVolumeMaterial");
        const auto decal_mask = output.find("DecalVolumeMask");
        if (decal_definition == output.end() || decal_mask == output.end() ||
            !typed_slot(decal_mask->second.child("image"), 21) ||
            !fields_have_widths(decal_definition->second, {{"flags", 4}, {"tint", 4}}) ||
            !decal_definition->second.constants.contains("color_mask") ||
            !decal_definition->second.constants.contains("surface_mask") ||
            !decal_definition->second.constants.contains("supported_flags")) {
            failure = {code, "FF24 decal layout lacks the original material or mask fields"};
            return false;
        }
        for (const auto name : {"color", "surface", "coverage"}) {
            if (!typed_slot(decal_definition->second.child(name), 21)) {
                failure = {code, std::format("FF24 decal material lacks image slot {}", name)};
                return false;
            }
        }
        const auto time_lapse = output.find("TimeLapseSky");
        const auto *sky_frames = time_lapse == output.end() ? nullptr : time_lapse->second.child("image_table_0");
        const auto *sky_motion = time_lapse == output.end() ? nullptr : time_lapse->second.child("image_table_1");
        const auto *sky_samples = time_lapse == output.end() ? nullptr : time_lapse->second.child("sample_records");
        const auto *sky_regions = objects->element->child("aux");
        const auto *sky_planes = sky_regions && sky_regions->element ? sky_regions->element->child("data") : nullptr;
        if (!rows_of(sky_frames, StructuredAction::array, 4) || !rows_of(sky_motion, StructuredAction::array, 4) ||
            !typed_slot(sky_frames->element->child("image"), 21) ||
            !typed_slot(sky_motion->element->child("image"), 21) || !rows_of(sky_samples, StructuredAction::array, 4) ||
            !scalar(*sky_samples->element, "displacement", 16) ||
            sky_frames->count_offset != sky_motion->count_offset ||
            sky_frames->count_offset != sky_samples->count_offset ||
            !rows_of(sky_regions, StructuredAction::array, 2) || !rows_of(sky_planes, StructuredAction::array, 4) ||
            !scalar(*sky_planes->element, "coefficients", 16) || !typed_slot(objects->element->child("material"), 11) ||
            !typed_slot(objects->element->child("time_lapse_sky"), 167)) {
            failure = {code, "FF24 collision environment lacks its sky regions, atlas frames or flow coefficients"};
            return false;
        }
        return true;
    }

    namespace {
        /** @brief 调用栈上的已进入记录，供配置计数按祖先层级找到来源位置。 */
        struct RecordAddress {
            std::uint64_t header;
            const RecordAddress *parent;
        };

        /// @brief 读取始终先求数量的数组。原生计数乘法按声明整数宽度回绕。
        bool eager_array(SourceState &source,
            std::uint64_t header,
            const RecordAddress &current,
            std::string_view record_name,
            const StructuredField &field,
            const StructuredRecord *&element,
            const table_fields::RowReader &read_rows,
            diagnostics::Failure &failure) {
            std::uint64_t present = 0;
            std::uint64_t count;
            if (field.bound_count) {
                const auto &bound = *field.bound_count;
                if (!source.value(header + field.offset, 8, present, failure)) {
                    return false;
                }
                if (!present) {
                    return true;
                }
                std::uint64_t rows, count_at;
                if (!source.value(header + bound.slot, 8, rows, failure) ||
                    !checked_add(rows, bound.offset, count_at, failure) ||
                    !source.value(count_at, bound.width, count, failure)) {
                    return false;
                }
            } else if (field.count_terms.empty()) {
                if ((field.signed_count && !source.value(header + field.offset, 8, present, failure)) ||
                    !source.value(header + field.count_offset, field.count_width, count, failure)) {
                    return false;
                }
                for (const auto offset : field.count_factors) {
                    std::uint64_t factor;
                    if (!source.value(header + offset, field.count_width, factor, failure)) {
                        return false;
                    }
                    count *= factor;
                }
                if (field.count_add) {
                    std::uint64_t addend;
                    if (!source.value(header + *field.count_add, field.count_width, addend, failure)) {
                        return false;
                    }
                    count += addend;
                }
                count = (count + field.count_round_up - 1) & ~(field.count_round_up - 1);
                if (field.count_width < 8) {
                    count &= (std::uint64_t{1} << (field.count_width * 8)) - 1;
                }
            } else {
                count = 1;
                for (const auto &term : field.count_terms) {
                    if (term.literal) {
                        count *= *term.literal;
                        continue;
                    }
                    const auto *owner = &current;
                    for (std::size_t step = 0; owner && step < term.ancestors; ++step) {
                        owner = owner->parent;
                    }
                    if (!owner) {
                        failure = {code, std::format("FF24 count for {} has no enclosing record", field.name)};
                        return false;
                    }
                    const auto base = owner->header;
                    std::uint64_t left = 0;
                    std::uint64_t factor;
                    if ((term.left_operand && !source.value(base + *term.left_operand, term.width, left, failure)) ||
                        !source.value(base + term.offset, term.width, factor, failure)) {
                        return false;
                    }
                    count *= term.difference ? factor - left : factor + left;
                }
                if (count || !field.count_bias_if_nonzero) {
                    count += field.count_bias;
                }
                count = (count & field.count_mask) / field.count_divisor;
                if (field.count_post_bias > UINT64_MAX - count) {
                    failure = {code, std::format("FF24 count for {} exceeds its representation", field.name)};
                    return false;
                }
                count += field.count_post_bias;
            }
            if (field.signed_count) {
                const auto signed_count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(count));
                if (present && signed_count < 0) {
                    failure = {"invalid_fastfile", std::format("FF24 {} has a negative row count", record_name)};
                    return false;
                }
                count = static_cast<std::size_t>(signed_count);
            }
            if (field.count_if_nonzero) {
                std::uint64_t selector;
                if (!source.value(header + *field.count_if_nonzero, 1, selector, failure)) {
                    return false;
                }
                if (!selector) {
                    count = 0;
                }
            }
            if (field.count_unless_equal) {
                std::uint64_t other;
                if (!source.value(header + *field.count_unless_equal, field.count_width, other, failure)) {
                    return false;
                }
                if (count == other) {
                    count = 0;
                }
            }
            if (!field.alternatives.empty()) {
                std::uint64_t selector;
                if (!source.value(header + field.selector_offset, field.selector_width, selector, failure)) {
                    return false;
                }
                element = field.array_element(selector);
            }
            const auto units = field.count_width == 8 ? count * field.stride : count;
            const auto stride = field.count_width == 8 ? 1 : field.stride;
            return source.read_fields(header + field.offset,
                units,
                stride,
                field.alignment - 1,
                field.presence,
                [&](std::uint64_t rows, diagnostics::Failure &issue) {
                return read_rows(rows, count, issue);
            },
                failure);
        }
    }

    namespace {
        struct ReadScope {
            std::optional<std::uint64_t> root_selection;
            const RecordAddress *parent_record = nullptr;
            std::optional<std::size_t> row_index;
            std::size_t recursive_depth = 0;
        };

        bool consume_record(SourceState &, std::uint64_t, const StructuredRecord &, ReadScope, diagnostics::Failure &);

        /// @brief 保留原生顺序，完整读取一个兄弟数组后再逐行进入其子树。
        bool consume_tree(SourceState &source,
            std::uint64_t header,
            const StructuredField &field,
            ReadScope scope,
            diagnostics::Failure &failure) {
            struct Rows {
                std::uint64_t base;
                std::size_t count, next = 0;
            };
            std::vector<Rows> pending;
            const auto append = [&](std::uint64_t base, std::size_t count, diagnostics::Failure &) {
                if (count) {
                    pending.push_back({base, count});
                }
                return true;
            };
            if (!table_fields::counted_fields(source,
                    header,
                    field.offset,
                    field.count_offset,
                    field.count_width,
                    field.stride,
                    field.alignment - 1,
                    true,
                    false,
                    append,
                    failure)) {
                return false;
            }
            const auto &record = *field.element;
            const auto &children = *record.tree_children;
            while (!pending.empty()) {
                auto &rows = pending.back();
                if (rows.next == rows.count) {
                    pending.pop_back();
                    continue;
                }
                const auto row = rows.base + rows.next * field.stride;
                scope.row_index = rows.next++;
                if (!consume_record(source, row, record, scope, failure) ||
                    !table_fields::counted_fields(source,
                        row,
                        children.slot,
                        children.count_offset,
                        children.count_width,
                        field.stride,
                        children.alignment - 1,
                        true,
                        false,
                        append,
                        failure)) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 仅新内联槽使用父表中同索引的已绑定原始数量，别名继续走引用绑定。
        bool indexed_array(SourceState &source,
            std::uint64_t slot,
            const StructuredField &field,
            std::optional<std::uint64_t> parent,
            std::optional<std::size_t> index,
            diagnostics::Failure &failure) {
            if (!parent || !index) {
                failure = {code, std::format("FF24 indexed array {} requires a parent row index", field.name)};
                return false;
            }
            std::uint64_t token;
            if (!source.value(slot, 8, token, failure)) {
                return false;
            }
            std::uint64_t count = 0;
            if (token == shared_inline || token == private_inline) {
                const auto &counts = *field.indexed_counts;
                std::uint64_t entries, count_at;
                if (!source.value(*parent + counts.offset, 8, entries, failure) ||
                    !checked_add(entries, *index * counts.stride, count_at, failure) ||
                    !source.value(count_at, counts.stride, count, failure)) {
                    return false;
                }
            }
            std::optional<std::uint64_t> output;
            return source.read_array(slot, count, field.stride, field.alignment - 1, false, output, failure);
        }

        bool consume_record(SourceState &source,
            std::uint64_t header,
            const StructuredRecord &record,
            ReadScope scope,
            diagnostics::Failure &failure) {
            if (!source.check_cancel(failure)) {
                return false;
            }
            if (record.recursion_limit && scope.recursive_depth >= *record.recursion_limit) {
                failure = {
                    "invalid_fastfile", std::format("FF24 {} exceeds the serialization nesting limit", record.name)};
                return false;
            }
            source.observe_layout(header, record.layout);
            if (record.root_selector &&
                !source.value(header + record.root_selector->offset,
                    record.root_selector->width,
                    scope.root_selection.emplace(),
                    failure)) {
                return false;
            }
            if (record.body_stream && !source.push_stream(*record.body_stream, failure)) {
                return false;
            }
            if (record.data_context && !source.push_field_context(*record.data_context, failure)) {
                return false;
            }
            const auto parent = scope.parent_record ? std::optional{scope.parent_record->header} : std::nullopt;
            const RecordAddress current{header, scope.parent_record};
            const auto index = scope.row_index;
            scope.parent_record = &current;
            scope.row_index.reset();
            for (const auto &field : record.fields) {
                if (field.when) {
                    const auto &condition = *field.when;
                    std::uint64_t selector;
                    if (!source.value(header + condition.offset, condition.width, selector, failure)) {
                        return false;
                    }
                    const bool selected =
                        std::ranges::find(condition.values, selector & condition.mask) != condition.values.end();
                    if (selected == condition.exclude) {
                        continue;
                    }
                }
                if (field.stream && !source.push_stream(*field.stream, failure)) {
                    return false;
                }
                switch (field.action) {
                case StructuredAction::asset: {
                    std::uint64_t kind = field.kind;
                    if (field.kind_from_parent) {
                        if (!parent) {
                            failure = {code, std::format("FF24 asset {} has no type selector record", field.name)};
                            return false;
                        }
                        if (!source.value(*parent + field.kind_from_parent->offset,
                                field.kind_from_parent->width,
                                kind,
                                failure)) {
                            return false;
                        }
                    }
                    if (!source.read_asset(header + field.offset, static_cast<std::uint32_t>(kind), failure)) {
                        return false;
                    }
                    break;
                }
                case StructuredAction::cstring:
                    if (!source.read_string(header + field.offset, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::script_string:
                    if (!source.read_script_string_index(header + field.offset, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::script_object:
                    if (!read_script_object(source, header + field.offset, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::payload:
                    if (!source.read_counted_payload(header,
                            field.offset,
                            field.count_offset,
                            field.count_width,
                            field.stride,
                            field.alignment - 1,
                            failure,
                            field.signed_count)) {
                        return false;
                    }
                    break;
                case StructuredAction::data_reference:
                    if (!source.read_data_reference(header + field.offset,
                            header + field.flags_offset,
                            header + field.count_offset,
                            field.payload_mask,
                            field.alignment,
                            failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::streamed_payload:
                    if (!source.read_streamed_payload(header + field.offset, header, field, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::selected_payload: {
                    auto selection = scope.root_selection;
                    if (field.selector_width &&
                        !source.value(
                            header + field.selector_offset, field.selector_width, selection.emplace(), failure)) {
                        return false;
                    }
                    if (!selection) {
                        failure = {code, std::format("FF24 payload {} has no active root selector", field.name)};
                        return false;
                    }
                    const auto *branch = field.payload_for(*selection);
                    if (branch &&
                        !source.read_fields(header + field.offset,
                            1,
                            branch->element->layout.size,
                            branch->alignment - 1,
                            branch->presence,
                            [&](std::uint64_t body, diagnostics::Failure &issue) {
                        return consume_record(source, body, *branch->element, scope, issue);
                    },
                            failure)) {
                        return false;
                    }
                    break;
                }
                case StructuredAction::notifications: {
                    std::uint64_t count;
                    if (!source.value(header + field.count_offset, field.count_width, count, failure) ||
                        !source.read_notifications(header + field.offset, count, field.presence, failure)) {
                        return false;
                    }
                    break;
                }
                case StructuredAction::variant: {
                    std::uint64_t selector;
                    if (!source.check_cancel(failure) ||
                        !source.value(header + field.selector_offset, field.selector_width, selector, failure)) {
                        return false;
                    }
                    if (const auto *child = field.alternative(selector);
                        child && !consume_record(source, header + field.offset, *child, scope, failure)) {
                        return false;
                    }
                    break;
                }
                case StructuredAction::inline_array:
                    for (std::size_t index = 0; index < *field.fixed_count; ++index) {
                        if (!consume_record(
                                source, header + field.offset + index * field.stride, *field.element, scope, failure)) {
                            return false;
                        }
                    }
                    break;
                case StructuredAction::embedded:
                    if (!consume_record(source, header + field.offset, *field.element, scope, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::linked_records: {
                    auto slot = header + field.offset;
                    for (;;) {
                        if (!source.check_cancel(failure)) {
                            return false;
                        }
                        std::optional<std::uint64_t> linked;
                        if (!source.read_array(slot, 1, field.stride, field.alignment - 1, true, linked, failure)) {
                            return false;
                        }
                        if (!linked) {
                            break;
                        }
                        if (!consume_record(source, *linked, *field.element, scope, failure)) {
                            return false;
                        }
                        slot = *linked + field.next_offset;
                    }
                    break;
                }
                case StructuredAction::indexed_array:
                    if (!indexed_array(source, header + field.offset, field, parent, index, failure)) {
                        return false;
                    }
                    break;
                case StructuredAction::array: {
                    const StructuredRecord *element = field.element;
                    if (element && element->tree_children) {
                        if (!consume_tree(source, header, field, scope, failure)) {
                            return false;
                        }
                        break;
                    }
                    ReadScope child_scope = scope;
                    child_scope.recursive_depth += field.recursive;
                    if (field.recursive && field.eager_count &&
                        child_scope.recursive_depth >= *element->recursion_limit) {
                        if (!source.check_cancel(failure)) {
                            return false;
                        }
                        failure = {"invalid_fastfile",
                            std::format("FF24 {} exceeds the serialization nesting limit", element->name)};
                        return false;
                    }
                    const auto read_rows = [&](std::uint64_t rows, std::size_t count, diagnostics::Failure &issue) {
                        if (!element ||
                            (element->fields.empty() && !element->body_stream && !element->data_context &&
                                !element->root_selector && !source.capture_fields)) {
                            return true;
                        }
                        for (std::size_t i = 0; i < count; ++i) {
                            child_scope.row_index = i;
                            if (!consume_record(source, rows + i * field.stride, *element, child_scope, issue)) {
                                return false;
                            }
                        }
                        return true;
                    };
                    if (field.fixed_count) {
                        if (!source.read_fields(header + field.offset,
                                *field.fixed_count,
                                field.stride,
                                field.alignment - 1,
                                field.presence,
                                [&](std::uint64_t rows, diagnostics::Failure &issue) {
                            return read_rows(rows, *field.fixed_count, issue);
                        },
                                failure)) {
                            return false;
                        }
                        break;
                    }
                    if (field.read_empty_slot) {
                        std::uint64_t selector = 1;
                        if (field.count_if_nonzero &&
                            !source.value(header + *field.count_if_nonzero, 1, selector, failure)) {
                            return false;
                        }
                        std::size_t count = 0;
                        if ((selector &&
                                !table_fields::signed_local_count(source,
                                    header + field.offset,
                                    header + field.count_offset,
                                    field.presence,
                                    count,
                                    failure)) ||
                            !source.read_fields(header + field.offset,
                                count,
                                field.stride,
                                field.alignment - 1,
                                field.presence,
                                [&](std::uint64_t rows, diagnostics::Failure &issue) {
                            return read_rows(rows, count, issue);
                        },
                                failure)) {
                            return false;
                        }
                        break;
                    }
                    const auto loaded = field.eager_count
                        ? eager_array(source, header, current, record.name, field, element, read_rows, failure)
                        : table_fields::counted_fields(source,
                              header,
                              field.offset,
                              field.count_offset,
                              field.count_width,
                              field.stride,
                              field.alignment - 1,
                              field.presence,
                              field.signed_count,
                              read_rows,
                              failure,
                              field.extra_count);
                    if (!loaded) {
                        return false;
                    }
                    break;
                }
                }
                if (field.stream && !source.pop_stream(failure)) {
                    return false;
                }
            }
            return (!record.data_context || source.pop_field_context(failure)) &&
                (!record.body_stream || source.pop_stream(failure));
        }
    }

    bool read_structured_record(
        SourceState &source, std::uint64_t header, const StructuredRecord &record, diagnostics::Failure &failure) {
        return consume_record(source, header, record, {}, failure);
    }
}
