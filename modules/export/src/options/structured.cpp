#include "common.hpp"
namespace qcodex::exporting {
    using namespace detail;
    bool StructuredConfiguration::values(
        SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &value = *this;
        operation_output = SettingsValue{{"pretty", value.pretty}};
        return true;
    }
    namespace detail {
        SettingsSchema OptionTraits<StructuredConfiguration>::schema(std::string_view format) {
            SettingsSchema result;
            auto &fields = result.fields;
            fields.push_back(field("pretty",
                localization::message("message.configuration.formatted_json"),
                "JSON",
                FieldType::boolean,
                true));
            return result;
        }
        bool OptionTraits<StructuredConfiguration>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!option_values(schema(format), source, version, values, operation_failure)) {
                return false;
            }
            operation_output = owned_options(StructuredConfiguration{values["pretty"].get<bool>()}, schema(format));
            return true;
        }
        bool OptionTraits<StructuredConfiguration>::validate(const StructuredConfiguration &value,
            const asset::AssetRef &sample,
            std::string_view format,
            diagnostics::Failure &operation_failure) {
            SettingsValue raw;
            if (!value.values(raw, operation_failure)) {
                return false;
            }
            SettingsValue filtered = SettingsValue::object_t{};
            for (const auto &f : schema(format).fields) {
                filtered[f.key] = raw[f.key];
            }
            if (SettingsValue validated_document; !option_values(
                    schema(format), filtered, schema(format).version, validated_document, operation_failure)) {
                return false;
            }
            return true;
        }
    }
}
