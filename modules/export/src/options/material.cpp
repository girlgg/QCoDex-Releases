#include "common.hpp"
namespace qcodex::exporting {
    using namespace detail;
    bool MaterialConfiguration::values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &value = *this;
        std::string texture_format_text;
        if (!detail::texture_format(value.texture_format, texture_format_text, operation_failure)) {
            return false;
        }
        std::string quality_text;
        if (!detail::quality(value.image.quality, quality_text, operation_failure)) {
            return false;
        }
        operation_output = SettingsValue{{"textures", value.textures},
            {"texture_format", std::move(texture_format_text)},
            {"quality", std::move(quality_text)},
            {"mip", static_cast<std::uint64_t>(value.image.mip)},
            {"allow_missing_textures", value.allow_missing_textures},
            {"pretty", value.pretty}};
        return true;
    }
    namespace detail {
        SettingsSchema OptionTraits<MaterialConfiguration>::schema(std::string_view format) {
            SettingsSchema result;
            auto &fields = result.fields;
            texture_fields(fields);
            fields.push_back(field("pretty",
                localization::message("message.configuration.formatted_json"),
                "JSON",
                FieldType::boolean,
                true));
            return result;
        }
        bool OptionTraits<MaterialConfiguration>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!option_values(schema(format), source, version, values, operation_failure)) {
                return false;
            }
            MaterialConfiguration result;
            result.textures = values["textures"].get<bool>();
            result.texture_format =
                values["texture_format"].get_string() == "png" ? TextureFormat::png : TextureFormat::dds;
            result.allow_missing_textures = values["allow_missing_textures"].get<bool>();
            ImageConfiguration image;
            const auto q = values["quality"].get<std::string>();
            image.quality = q == "local_highest" ? ImageQuality::local_highest
                : q == "highest"                 ? ImageQuality::highest
                                                 : ImageQuality::mip;
            image.mip = values["mip"].as<std::uint32_t>();
            result.image = image;
            result.pretty = values["pretty"].get<bool>();
            operation_output = owned_options(result, schema(format));
            return true;
        }
        bool OptionTraits<MaterialConfiguration>::validate(const MaterialConfiguration &value,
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
