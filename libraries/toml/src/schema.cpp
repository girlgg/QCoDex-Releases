#include <qcodex/toml/schema.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <array>
#include <glaze/toml.hpp>
#include <optional>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>

namespace qcodex::toml {
    namespace {
        bool builtin(std::string_view name) {
            constexpr std::array names = {"any", "string", "integer", "number", "boolean", "array", "table"};
            return std::ranges::find(names, name) != names.end();
        }
        diagnostics::Failure invalid(std::string_view path, localization::Text detail) {
            return {"invalid_toml_schema_value", localization::message("message.schema.invalid_value", {path, detail})};
        }
        [[noreturn]] void declaration_defect(std::string_view path, std::string_view detail) {
            diagnostics::fatal(std::string(path) + ": " + std::string(detail));
        }
    } // namespace
    Schema::Schema(std::string_view declaration, std::string_view origin) {
        // 类型名及 fields 键由结构声明动态定义；Glaze 直接读 TOML，随后编译为普通节点。
        glz::generic_sorted_u64 document;
        constexpr glz::opts options{.format = glz::TOML, .error_on_unknown_keys = false};
        if (const auto error = glz::read<options>(document, declaration)) {
            declaration_defect(origin, glz::format_error(error, declaration));
        }
        std::uint32_t version = 0;
        if (!document.is_object() || !document.contains("schema_version") ||
            !serialization::read_integer_value(document.at("schema_version"), version) || version != 1 ||
            !document.contains("types") || !document.at("types").is_object()) {
            declaration_defect(origin, "unsupported structure schema");
        }
        for (const auto &[name, node] : document.at("types").get_object()) {
            if (builtin(name) || !node.is_object() || !node.contains("kind") || !node.at("kind").is_string()) {
                declaration_defect(name, "invalid type declaration");
            }
            Node compiled;
            const auto &kind = node.at("kind").get_string();
            if (kind == "table") {
                if (!node.contains("fields") || !node.at("fields").is_object()) {
                    declaration_defect(name, "table requires fields declaration");
                }
                for (const auto &[field, type_name] : node.at("fields").get_object()) {
                    if (!type_name.is_string()) {
                        declaration_defect(name, "field type must be a string");
                    }
                    compiled.fields.emplace(field, type_name.get_string());
                }
                if (node.contains("required")) {
                    if (!node.at("required").is_array()) {
                        declaration_defect(name, "required must be an array");
                    }
                    for (const auto &field : node.at("required").get_array()) {
                        if (!field.is_string()) {
                            declaration_defect(name, "required field must be a string");
                        }
                        compiled.required.push_back(field.get_string());
                    }
                }
                if (node.contains("additional_fields")) {
                    if (!node.at("additional_fields").is_boolean()) {
                        declaration_defect(name, "additional_fields must be boolean");
                    }
                    compiled.additional_fields = node.at("additional_fields").get_boolean();
                }
            } else if (kind == "array") {
                if (!node.contains("items") || !node.at("items").is_string()) {
                    declaration_defect(name, "array requires item type");
                }
                compiled.array = true;
                compiled.items = node.at("items").get_string();
            } else {
                declaration_defect(name, "unknown type kind");
            }
            nodes.emplace(name, std::move(compiled));
        }
        for (const auto &[name, node] : nodes) {
            if (node.array) {
                (void)type(node.items);
            } else {
                for (const auto &[field, type_name] : node.fields) {
                    (void)type(type_name);
                }
                for (const auto &field : node.required) {
                    if (!node.fields.contains(field)) {
                        declaration_defect(name, "required field has no declaration");
                    }
                }
            }
        }
    }
    Schema::Type Schema::type(std::string_view name) const {
        if (!builtin(name) && !nodes.contains(name)) {
            declaration_defect(name, "unknown schema type");
        }
        return {this, std::string(name)};
    }

    bool Schema::validate(const glz::generic_sorted_u64 &value,
        const Type &selected,
        std::string_view origin,
        diagnostics::Failure &operation_failure) const {
        if (selected.owner != this) {
            declaration_defect(origin, "schema type belongs to another declaration");
        }
        return validate_value(value, selected.name, std::string(origin), operation_failure);
    }
    bool Schema::validate_value(const glz::generic_sorted_u64 &value,
        std::string_view selected,
        const std::string &path,
        diagnostics::Failure &operation_failure) const {
        if (builtin(selected)) {
            const bool valid = selected == "any" || (selected == "string" && value.is_string()) ||
                (selected == "integer" && (value.is_int64() || value.is_uint64())) ||
                (selected == "number" && value.is_number()) || (selected == "boolean" && value.is_boolean()) ||
                (selected == "array" && value.is_array()) || (selected == "table" && value.is_object());
            if (!valid) {
                operation_failure = invalid(path, localization::message("message.schema.expected_type", {selected}));
                return false;
            }
            return true;
        }
        const auto &node = nodes.at(std::string(selected));
        if (node.array) {
            if (!value.is_array()) {
                operation_failure = invalid(path, localization::message("message.schema.expected_type", {"array"}));
                return false;
            }
            for (std::size_t i = 0; i < value.size(); ++i) {
                if (!validate_value(
                        value.get_array()[i], node.items, path + "[" + std::to_string(i) + "]", operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        if (!value.is_object()) {
            operation_failure = invalid(path, localization::message("message.schema.expected_type", {"table"}));
            return false;
        }
        const auto &fields = node.fields;
        for (const auto &field : node.required) {
            if (!value.contains(field)) {
                operation_failure = invalid(path, localization::message("message.schema.missing_field", {field}));
                return false;
            }
        }
        for (const auto &[key, item] : value.get_object()) {
            const auto field = fields.find(key);
            if (field == fields.end()) {
                if (!node.additional_fields) {
                    operation_failure = invalid(path, localization::message("message.schema.unknown_field", {key}));
                    return false;
                }
            } else if (!validate_value(item, field->second, path + "." + key, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::toml
