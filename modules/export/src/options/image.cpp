#include "common.hpp"
namespace qcodex::exporting {
    using namespace detail;
    bool ImageConfiguration::values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &value = *this;
        std::string quality_text;
        if (!detail::quality(value.quality, quality_text, operation_failure)) {
            return false;
        }
        operation_output = SettingsValue{{"quality", std::move(quality_text)},
            {"mip", static_cast<std::uint64_t>(value.mip)},
            {"exposure", value.exposure},
            {"channel_views", value.channel_views}};
        return true;
    }
    bool DdsExportOptions::values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        std::string quality_text;
        if (!detail::quality(quality, quality_text, operation_failure)) {
            return false;
        }
        operation_output = SettingsValue{{"quality", quality_text}, {"mip", static_cast<std::uint64_t>(mip)}};
        return true;
    }
    namespace detail {
        SettingsSchema OptionTraits<PngExportOptions>::schema(std::string_view format) {
            SettingsSchema result;
            auto &fields = result.fields;
            quality_fields(fields);
            fields.push_back(field("exposure",
                localization::message("message.configuration.hdr_exposure"),
                "PNG",
                FieldType::real,
                1.0,
                .25,
                4));
            fields.push_back(field("channel_views",
                localization::message("message.configuration.include_grayscale_channel_images"),
                "PNG",
                FieldType::boolean,
                false));

            return result;
        }
        bool OptionTraits<PngExportOptions>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!option_values(schema(format), source, version, values, operation_failure)) {
                return false;
            }
            PngExportOptions image;
            const auto q = values["quality"].get<std::string>();
            image.quality = q == "local_highest" ? ImageQuality::local_highest
                : q == "highest"                 ? ImageQuality::highest
                                                 : ImageQuality::mip;
            image.mip = values["mip"].as<std::uint32_t>();
            image.exposure = values["exposure"].as<float>();
            image.channel_views = values["channel_views"].get<bool>();

            operation_output = owned_options(image, schema(format));
            return true;
        }
        bool OptionTraits<PngExportOptions>::validate(const PngExportOptions &value,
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
        SettingsSchema OptionTraits<DdsExportOptions>::schema(std::string_view) {
            SettingsSchema schema;
            quality_fields(schema.fields);
            return schema;
        }
        bool OptionTraits<DdsExportOptions>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!option_values(schema(format), source, version, values, operation_failure)) {
                return false;
            }
            DdsExportOptions options;
            const auto q = values["quality"].get<std::string>();
            options.quality = q == "local_highest" ? ImageQuality::local_highest
                : q == "highest"                   ? ImageQuality::highest
                                                   : ImageQuality::mip;
            options.mip = values["mip"].as<std::uint32_t>();
            operation_output = owned_options(options, schema(format));
            return true;
        }
        bool OptionTraits<DdsExportOptions>::validate(const DdsExportOptions &options,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!options.values(values, operation_failure)) {
                return false;
            }
            if (SettingsValue validated_document;
                !option_values(schema(format), values, 1, validated_document, operation_failure)) {
                return false;
            }
            return true;
        }

    }
}
