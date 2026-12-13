#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <glaze/json/generic.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/toml/document.hpp>
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::iw_fastfile {
    namespace {
        using Value = glz::generic_sorted_u64;
        using Word = SourceWord;

        const Value *member(const Value &value, std::string_view name) {
            if (!value.is_object() || !value.contains(name)) {
                return nullptr;
            }
            return &value.at(name);
        }

        template<class Integer> bool integer(const Value &value, std::string_view name, Integer &output) {
            const auto *item = member(value, name);
            return item && serialization::read_integer_value(*item, output);
        }

        bool flag(const Value &value, std::string_view name, bool &output) {
            const auto *item = member(value, name);
            if (item) {
                if (!item->is_boolean()) {
                    return false;
                }
                output = item->get_boolean();
            }
            return true;
        }
    }

    bool read_layout_document(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        glz::generic_sorted_u64 &document,
        diagnostics::Failure &failure) {
        const auto override_path = config / L"asset-layouts" / filename;
        std::error_code status_error;
        const bool overridden = !config.empty() && std::filesystem::exists(override_path, status_error);
        if (status_error) {
            failure = {"invalid_iw_asset_layout", status_error.message()};
            return false;
        }
        const auto layout_path = overridden ? override_path : executable_directory / L"asset-layouts" / filename;
        return io::load_text_utf8(layout_path, text, failure, 1024 * 1024) &&
            toml::parse_declaration(text, filename, document, failure);
    }

    bool RecordLayoutReader::invalid(
        std::string_view location, std::string_view problem, diagnostics::Failure &failure) const {
        failure = {std::string(code), std::format("{} [{}]: {}", origin, location, problem)};
        return false;
    }

    bool RecordLayoutReader::record(std::string_view name,
        bool stream,
        std::span<const std::string_view> children,
        std::span<const Width> required,
        RecordLayout &output,
        diagnostics::Failure &failure) const {
        const auto *definition = member(structures, name);
        if (!definition || !integer(*definition, "size", output.size) || !output.size || output.size > max_size) {
            return invalid(name, std::format("size must be between 1 and {} bytes", max_size), failure);
        }
        if (stream && (!integer(*definition, "child_stream", output.child_stream) || output.child_stream >= 16)) {
            return invalid(name, "invalid child_stream", failure);
        }
        const auto *fields = member(*definition, "fields");
        if (!fields || !fields->is_object()) {
            return invalid(name, "missing fields table", failure);
        }
        const auto decode_field = [&](const Value &value, RecordLayout::Field &field) {
            const auto *encoding = member(value, "encoding");
            const auto *embedded = member(value, "record");
            if (embedded) {
                const auto *nested = embedded->is_string() ? member(structures, embedded->get_string()) : nullptr;
                if (!nested || member(value, "width") || !integer(*nested, "size", field.width)) {
                    return false;
                }
                if (member(value, "fixed_count")) {
                    std::size_t count;
                    if (!integer(value, "fixed_count", count) || !count || !field.width ||
                        count > output.size / field.width) {
                        return false;
                    }
                    field.width *= count;
                }
            } else if (!integer(value, "width", field.width)) {
                return false;
            }
            if (!integer(value, "at", field.offset) || !field.width || field.offset >= output.size ||
                field.width > output.size - field.offset || !encoding || !encoding->is_string() ||
                !flag(value, "hexadecimal", field.hexadecimal) || !flag(value, "padding", field.padding) ||
                !flag(value, "unknown_use", field.unknown_use)) {
                return false;
            }
            field.encoding = encoding->get_string();
            return true;
        };
        for (const auto &[field_name, value] : fields->get_object()) {
            RecordLayout::Field field;
            if (!decode_field(value, field)) {
                return invalid(std::format("{}.{}", name, field_name), "invalid field range or encoding", failure);
            }
            output.fields.emplace(field_name, std::move(field));
        }
        for (const auto &[field_name, field] : output.fields) {
            output.words.push_back({field_name,
                field.offset,
                field.width,
                field.encoding,
                field.hexadecimal,
                field.padding,
                field.unknown_use});
        }
        std::ranges::sort(output.words, {}, &Word::offset);
        std::size_t end = 0;
        for (const auto &field : output.words) {
            if (field.offset < end) {
                return invalid(std::format("{}.{}", name, field.name), "overlapping fields", failure);
            }
            end = field.offset + field.width;
        }
        std::map<std::string, std::vector<std::string>, std::less<>> replacements;
        if (const auto *overlays = member(*definition, "overlays")) {
            if (!overlays->is_object()) {
                return invalid(name, "overlays must be a table", failure);
            }
            for (const auto &[field_name, value] : overlays->get_object()) {
                const auto location = std::format("{}.{}", name, field_name);
                RecordLayout::Field field;
                const auto *replaced = member(value, "replaces");
                if (!decode_field(value, field) || output.fields.contains(field_name) || !replaced ||
                    !replaced->is_array() || replaced->get_array().empty()) {
                    return invalid(location, "invalid replacement field", failure);
                }
                auto projected = output.words;
                auto &names = replacements[field_name];
                for (const auto &removed : replaced->get_array()) {
                    if (!removed.is_string() || std::erase_if(projected, [&](const auto &word) {
                        return word.name == removed.get_string();
                    }) != 1) {
                        return invalid(location, "unknown or repeated replaced field", failure);
                    }
                    names.push_back(removed.get_string());
                }
                const auto it = output.fields.emplace(field_name, std::move(field)).first;
                const auto &alternative = it->second;
                projected.push_back({it->first,
                    alternative.offset,
                    alternative.width,
                    alternative.encoding,
                    alternative.hexadecimal,
                    alternative.padding,
                    alternative.unknown_use});
                std::ranges::sort(projected, {}, &Word::offset);
                std::size_t projected_end = 0;
                for (const auto &word : projected) {
                    if (word.offset < projected_end) {
                        return invalid(location, "replacement overlaps another field in its projection", failure);
                    }
                    projected_end = word.offset + word.width;
                }
                output.projections.emplace(field_name, std::move(projected));
            }
        }
        if (const auto *groups = member(*definition, "projection_groups")) {
            if (!groups->is_object()) {
                return invalid(name, "projection_groups must be a table", failure);
            }
            for (const auto &[group_name, choices] : groups->get_object()) {
                const auto location = std::format("{}.{}", name, group_name);
                if (output.fields.contains(group_name) || !choices.is_array() || choices.get_array().empty()) {
                    return invalid(location, "invalid projection group", failure);
                }
                auto projected = output.words;
                for (const auto &choice : choices.get_array()) {
                    const auto selected =
                        choice.is_string() ? replacements.find(choice.get_string()) : replacements.end();
                    if (selected == replacements.end() ||
                        std::ranges::find(projected, selected->first, &Word::name) != projected.end()) {
                        return invalid(location, "unknown or duplicate overlay in projection group", failure);
                    }
                    std::erase_if(projected, [&](const auto &word) {
                        return std::ranges::find(selected->second, word.name) != selected->second.end();
                    });
                    const auto alternative = output.fields.find(selected->first);
                    const auto &field = alternative->second;
                    projected.push_back({alternative->first,
                        field.offset,
                        field.width,
                        field.encoding,
                        field.hexadecimal,
                        field.padding,
                        field.unknown_use});
                }
                std::ranges::sort(projected, {}, &Word::offset);
                std::size_t projected_end = 0;
                for (const auto &field : projected) {
                    if (field.offset < projected_end) {
                        return invalid(location, "overlapping fields in projection group", failure);
                    }
                    projected_end = field.offset + field.width;
                }
                output.projections.emplace(group_name, std::move(projected));
            }
        }
        for (const auto &[field_name, width] : required) {
            const auto field = output.fields.find(field_name);
            if (field == output.fields.end() || field->second.width != width || field->second.padding) {
                return invalid(
                    std::format("{}.{}", name, field_name), "missing required field or incorrect width", failure);
            }
        }
        const auto *order = member(*definition, "read_order");
        const auto *repeats = member(*definition, "repeat_reads");
        std::vector<std::size_t> remaining(children.size(), 1);
        std::size_t step_count = children.size();
        if (repeats) {
            if (!repeats->is_array() || repeats->get_array().empty()) {
                return invalid(name, "repeat_reads must list explicit repeated children", failure);
            }
            for (const auto &step : repeats->get_array()) {
                const auto child = step.is_string() ? std::ranges::find(children, step.get_string()) : children.end();
                if (child == children.end()) {
                    return invalid(name, "unknown repeat_reads child", failure);
                }
                ++remaining[static_cast<std::size_t>(child - children.begin())];
                ++step_count;
            }
        }
        if (!children.empty() && (!order || !order->is_array() || order->get_array().size() != step_count)) {
            return invalid(name, "read_order must include each child and its declared repetitions", failure);
        }
        if (order && order->is_array()) {
            for (const auto &step : order->get_array()) {
                const auto child = step.is_string() ? std::ranges::find(children, step.get_string()) : children.end();
                if (child == children.end()) {
                    return invalid(name, "unknown read_order child", failure);
                }
                const auto index = static_cast<std::size_t>(child - children.begin());
                const auto field = output.fields.find(*child);
                const auto required_width = std::ranges::find(required, *child, &Width::first);
                const auto expected_width = required_width == required.end() ? 8 : required_width->second;
                if (!remaining[index] || !member(*fields, *child) || field == output.fields.end() ||
                    field->second.width != expected_width || field->second.padding) {
                    return invalid(std::format("{}.{}", name, *child), "duplicated or invalid child slot", failure);
                }
                --remaining[index];
                output.read_order.push_back(index);
            }
        }
        return true;
    }

    bool RecordLayoutReader::array_count(std::string_view record_name,
        std::string_view array,
        std::size_t width,
        RecordLayout &layout,
        diagnostics::Failure &failure) const {
        const auto *definition = member(structures, record_name);
        const auto *fields = definition ? member(*definition, "fields") : nullptr;
        const auto *schema = fields ? member(*fields, array) : nullptr;
        const auto *count = schema ? member(*schema, "count") : nullptr;
        const auto array_field = layout.fields.find(array);
        if (array_field != layout.fields.end() && count && count->is_string()) {
            const auto field = layout.fields.find(count->get_string());
            if (member(*fields, count->get_string()) && field != layout.fields.end() && field->second.width == width &&
                !field->second.padding) {
                array_field->second.count_offset = field->second.offset;
                return true;
            }
        }
        return invalid(std::format("{}.{}", record_name, array), "missing or invalid array count field", failure);
    }
}
