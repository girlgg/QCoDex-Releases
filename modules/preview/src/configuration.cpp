#include <qcodex/localization/message.hpp>
#include "configuration.hpp"
#include <algorithm>

namespace qcodex::preview {
    bool normalize_settings(const SettingsSchema &schema,
        const Configuration &supplied,
        Configuration &operation_output,
        diagnostics::Failure &operation_failure) {
        if (supplied.schema_version != schema.version) {
            operation_failure = diagnostics::Failure{"configuration_version",
                qcodex::localization::message("message.configuration.preview_configuration_version_does_not_match")};
            return false;
        }
        if (!supplied.values.is_object()) {
            operation_failure = diagnostics::Failure{"invalid_configuration",
                qcodex::localization::message("message.configuration.preview_options_must_be_an_object")};
            return false;
        }
        for (const auto &[key, item] : supplied.values.get_object()) {
            if (std::ranges::none_of(schema.fields, [&](const auto &f) {
                return f.key == key;
            })) {
                operation_failure = diagnostics::Failure{"unknown_option",
                    qcodex::localization::message("message.configuration.unknown_preview_option", {key})};
                return false;
            }
        }
        Configuration result;
        result.schema_version = schema.version;
        for (const auto &field : schema.fields) {
            auto value = supplied.values.contains(field.key) ? supplied.values.at(field.key) : field.default_value;
            if (!(field.optional && value.is_null())) {
                bool valid = value.is_boolean();
                if (field.type == ParameterType::integer) {
                    std::int64_t number = 0;
                    valid = serialization::read_integer_value(value, number) && number >= field.minimum &&
                        number <= field.maximum;
                } else if (field.type == ParameterType::string) {
                    valid = value.is_string() && !value.get_string().empty();
                } else if (field.type == ParameterType::array) {
                    valid = value.is_array();
                }
                if (!valid) {
                    operation_failure = diagnostics::Failure{"invalid_option",
                        qcodex::localization::message(
                            "message.configuration.invalid_preview_option_value_or_range", {field.key})};
                    return false;
                }
            }
            result.values[field.key] = std::move(value);
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
