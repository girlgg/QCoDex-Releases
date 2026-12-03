#include "program_declarations.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/toml/document.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <set>

namespace qcodex::materials::declarations {
    bool read_input_registry(
        std::string_view text, std::string_view origin, InputRegistry &output, diagnostics::Failure &failure) {
        InputRegistry candidate;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(candidate, text); error) {
            failure = {"material_config_invalid", std::string(origin) + ": " + glz::format_error(error, text)};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
}
namespace qcodex::materials {
    bool declaration_text(const Declaration &value, localization::Text &output, diagnostics::Failure &failure) {
        if (value.is_string()) {
            output = value.get_string();
            return true;
        }
        if (!value.is_object() || !value.contains("text_id") || !value.at("text_id").is_string() ||
            value.at("text_id").get_string().empty() || value.size() > (value.contains("args") ? 2u : 1u) ||
            (value.contains("args") && !value.at("args").is_array())) {
            failure = {"invalid_material_text", localization::message("localization.invalid_text_reference")};
            return false;
        }
        localization::Message message{value.at("text_id").get_string(), {}, -1};
        if (value.contains("args")) {
            for (const auto &argument : value.at("args").get_array()) {
                if (argument.is_string()) {
                    message.arguments.emplace_back(argument.get_string());
                } else if (argument.is_uint64()) {
                    message.arguments.emplace_back(declarations::builtin<std::uint64_t>(argument));
                } else if ((argument.is_int64() || argument.is_uint64())) {
                    message.arguments.emplace_back(declarations::builtin<std::int64_t>(argument));
                } else if (argument.holds<double>()) {
                    message.arguments.emplace_back(declarations::builtin<double>(argument));
                } else if (argument.is_boolean()) {
                    message.arguments.emplace_back(declarations::builtin<bool>(argument));
                } else {
                    failure = {"invalid_material_text", localization::message("localization.invalid_text_reference")};
                    return false;
                }
            }
        }
        output = localization::Text(std::move(message));
        return true;
    }
    namespace {
        bool declaration_array(const Declaration &node,
            const char *key,
            const Declaration::array_t *&output,
            diagnostics::Failure &failure) {
            static const Declaration::array_t empty;
            if (node.is_object() && !node.contains(key)) {
                output = &empty;
                return true;
            }
            if (!node.is_object() || !node.at(key).is_array()) {
                failure = {"material_config_invalid", "Expected a program array"};
                return false;
            }
            output = &node.at(key).get_array();
            return true;
        }
    }
    bool load_program_specification(const std::map<std::string, std::string_view, std::less<>> &files,
        std::string_view origin,
        ProgramDeclaration &output,
        diagnostics::Failure &failure,
        std::string_view input_schema) {
        const auto found = files.find(origin);
        if (found == files.end()) {
            failure = {"material_config_invalid", "Missing program specification: " + std::string(origin)};
            return false;
        }
        ProgramDeclaration candidate;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(candidate, found->second); error) {
            failure = {"material_config_invalid", std::string(origin) + ": " + glz::format_error(error, found->second)};
            return false;
        }
        if (!candidate.manifest.is_object() || !candidate.manifest.contains("id")) {
            failure = {"material_config_invalid", "Program identity is absent: " + std::string(origin)};
            return false;
        }
        if (!input_schema.empty()) {
            const auto registry = files.find("native-program-inputs.json");
            if (registry != files.end()) {
                declarations::InputRegistry registrations;
                if (!declarations::read_input_registry(registry->second, registry->first, registrations, failure)) {
                    return false;
                }
                std::set<std::string> registered_variants;
                for (const auto &registration : registrations.inputs) {
                    if (registration.schema != input_schema || registration.program != candidate.program ||
                        registration.algorithm != candidate.manifest.at("id").get_string()) {
                        continue;
                    }
                    if (!registered_variants.insert(registration.variant).second) {
                        failure = {"material_config_invalid", "Duplicate concrete program input registration"};
                        return false;
                    }
                    const auto resource = files.find(registration.source);
                    if (resource == files.end() || !registration.source.starts_with("inputs/")) {
                        failure = {"material_config_invalid", "Missing native input resource: " + registration.source};
                        return false;
                    }
                    Declaration inputs;
                    if (!toml::parse_declaration(resource->second, registration.source, inputs, failure)) {
                        return false;
                    }
                    if (registration.variant.empty()) {
                        candidate.manifest["provider_inputs"] = std::move(inputs);
                    } else {
                        if (!candidate.manifest.contains("program_variants")) {
                            failure = {"material_config_invalid", "Native inputs reference an absent program variant"};
                            return false;
                        }
                        auto &variants = candidate.manifest.at("program_variants").get_array();
                        auto variant = std::ranges::find_if(variants, [&](const auto &value) {
                            return value.at("key").get_string() == registration.variant;
                        });
                        if (variant == variants.end()) {
                            failure = {"material_config_invalid", "Native inputs reference an unknown program variant"};
                            return false;
                        }
                        (*variant)["provider_inputs"] = std::move(inputs);
                    }
                }
            }
        }
        output = std::move(candidate);
        return true;
    }
    bool effective_program_manifest(Declaration m,
        std::string_view variant,
        Declaration &operation_output,
        diagnostics::Failure &operation_failure) {
        if (variant.empty()) {
            operation_output = m;
            return true;
        }
        const auto requested = std::string(variant);
        const Declaration::array_t *read_1;
        if (!declaration_array(m, "program_variants", read_1, operation_failure)) {
            return false;
        }
        const auto &variants = (*read_1);
        auto found = variants.end();
        for (auto at = variants.begin(); at != variants.end(); ++at) {
            const Declaration *key_field;
            if (!declarations::field((*at), "key", key_field, operation_failure)) {
                return false;
            }
            if (key_field->is_string() && key_field->get_string() == requested) {
                found = at;
                break;
            }
        }
        if (found == variants.end()) {
            operation_failure = diagnostics::Failure{"material_config_invalid",
                qcodex::localization::message(
                    "message.program-declarations.unknown_material_variant", {std::string(variant)})};
            return false;
        }
        const auto child = *found;
        m.get_object().erase("program_variants");
        for (const auto &[key, value] : child.get_object()) {
            if (key != "key" && key != "when_u32") {
                m[key] = value;
            }
        }
        operation_output = m;
        return true;
    }
    bool preview_geometry_inputs(const Declaration &manifest,
        std::vector<material::PreviewBasisInput> &operation_output,
        diagnostics::Failure &operation_failure) {
        std::vector<material::PreviewBasisInput> result;
        const auto keys =
            [](const Declaration &value, std::string_view allowed, diagnostics::Failure &callback_failure) -> bool {
            if (!value.is_object()) {
                callback_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message(
                        "message.program-declarations.preview_geometry_declaration_needs_a_table")};
                return false;
            }
            const auto names = " " + std::string(allowed) + " ";
            for (const auto &[key, v] : value.get_object()) {
                if (names.find(" " + key + " ") == names.npos) {
                    callback_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.program-declarations.unknown_preview_geometry_field", {key})};
                    return false;
                }
            }
            return true;
        };
        const Declaration::array_t *read_20;
        if (!declaration_array(manifest, "preview_geometry", read_20, operation_failure)) {
            return false;
        }
        for (const auto &declared : (*read_20)) {
            if (!keys(declared, "point axis_signs outputs paired_caps duplicate_single note", operation_failure)) {
                return false;
            }

            material::PreviewBasisInput input;
            const Declaration *point_field;
            if (!declarations::field(declared, "point", point_field, operation_failure)) {
                return false;
            }
            input.point = declarations::builtin<std::array<float, 2>>((*point_field));
            const Declaration *axis_signs_field;
            if (!declarations::field(declared, "axis_signs", axis_signs_field, operation_failure)) {
                return false;
            }
            input.axis_signs = declarations::builtin<std::array<float, 3>>((*axis_signs_field));
            bool read_3;
            if (!declarations::optional(declared, "paired_caps", false, read_3, operation_failure)) {
                return false;
            }
            input.paired_caps = std::move(read_3);
            bool read_4;
            if (!declarations::optional(declared, "duplicate_single", false, read_4, operation_failure)) {
                return false;
            }
            input.duplicate_single = std::move(read_4);
            std::string read_5;
            if (!declarations::optional(declared, "note", std::string{}, read_5, operation_failure)) {
                return false;
            }
            input.note = std::move(read_5);
            if (!std::ranges::all_of(input.point,
                    [](float v) {
                return std::isfinite(v);
            }) ||
                !std::ranges::all_of(input.axis_signs, [](float v) {
                return v == 1 || v == -1;
            })) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message(
                        "message.program-declarations.invalid_preview_basis_query_or_axis_signs")};
                return false;
            }
            std::set<std::string> names;
            const Declaration::array_t *read_19;
            if (!declaration_array(declared, "outputs", read_19, operation_failure)) {
                return false;
            }
            for (const auto &output : (*read_19)) {
                if (!keys(output, "anchor axis_u axis_v axis_w", operation_failure)) {
                    return false;
                }

                const Declaration *anchor_field;
                if (!declarations::field(output, "anchor", anchor_field, operation_failure)) {
                    return false;
                }
                std::string read_7;
                if (!declarations::scalar((*anchor_field), read_7, operation_failure)) {
                    return false;
                }
                const Declaration *axis_u_field;
                if (!declarations::field(output, "axis_u", axis_u_field, operation_failure)) {
                    return false;
                }
                std::string read_9;
                if (!declarations::scalar((*axis_u_field), read_9, operation_failure)) {
                    return false;
                }
                const Declaration *axis_v_field;
                if (!declarations::field(output, "axis_v", axis_v_field, operation_failure)) {
                    return false;
                }
                std::string read_11;
                if (!declarations::scalar((*axis_v_field), read_11, operation_failure)) {
                    return false;
                }
                const Declaration *axis_w_field;
                if (!declarations::field(output, "axis_w", axis_w_field, operation_failure)) {
                    return false;
                }
                std::string read_13;
                if (!declarations::scalar((*axis_w_field), read_13, operation_failure)) {
                    return false;
                }
                material::PreviewBasisFields fields{
                    std::move(read_7), std::move(read_9), std::move(read_11), std::move(read_13)};
                for (const auto *name : {&fields.anchor, &fields.axis_u, &fields.axis_v, &fields.axis_w}) {
                    if (name->empty() || !names.insert(*name).second) {
                        operation_failure = diagnostics::Failure{"material_config_invalid",
                            qcodex::localization::message("message.projection.empty_or_repeated_preview_basis_field")};
                        return false;
                    }
                    const Declaration::array_t *read_18;
                    if (!declaration_array(manifest, "param", read_18, operation_failure)) {
                        return false;
                    }
                    const auto read_14 = read_18;
                    const auto &parameters = (*std::move(read_14));
                    auto p = parameters.end();
                    for (auto at = parameters.begin(); at != parameters.end(); ++at) {
                        const Declaration *name_field;
                        if (!declarations::field((*at), "name", name_field, operation_failure)) {
                            return false;
                        }
                        if (name_field->is_string() && name_field->get_string() == *name) {
                            p = at;
                            break;
                        }
                    }
                    bool condition_read_19 = static_cast<bool>(p == parameters.end());
                    if (!condition_read_19) {
                        const Declaration *type_field;
                        if (!declarations::field((*p), "type", type_field, operation_failure)) {
                            return false;
                        }
                        bool condition_read_18 =
                            static_cast<bool>(!type_field->is_string() || type_field->get_string() != "vec3f");
                        if (!condition_read_18) {
                            bool read_17;
                            if (!declarations::optional((*p), "editable", false, read_17, operation_failure)) {
                                return false;
                            }
                            condition_read_18 = static_cast<bool>(!std::move(read_17));
                        }
                        condition_read_19 = static_cast<bool>(condition_read_18);
                    }
                    if (condition_read_19) {
                        operation_failure = diagnostics::Failure{"material_config_invalid",
                            qcodex::localization::message(
                                "message.program-declarations.preview_basis_requires_an_editable_vec3f_parameter",
                                {*name})};
                        return false;
                    }
                }
                input.outputs.push_back(std::move(fields));
            }

            if (input.outputs.empty()) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.program-declarations.preview_basis_needs_output_fields")};
                return false;
            }
            result.push_back(std::move(input));
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::materials
