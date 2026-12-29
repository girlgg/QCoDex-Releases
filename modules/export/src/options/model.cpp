#include "common.hpp"
namespace qcodex::exporting {
    using namespace detail;
    bool ModelConfiguration::values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &value = *this;
        std::string lod_mode_text;
        if (!detail::lod_mode(value.lod_mode, lod_mode_text, operation_failure)) {
            return false;
        }
        std::string texture_format_text;
        if (!detail::texture_format(value.texture_format, texture_format_text, operation_failure)) {
            return false;
        }
        std::string quality_text;
        if (!detail::quality(value.image.quality, quality_text, operation_failure)) {
            return false;
        }
        SettingsValue dependencies;
        if (!dependency_values(value.dependency_selections, dependencies, operation_failure)) {
            return false;
        }
        operation_output = SettingsValue{{"scale", value.scale == .000001f ? .000001 : double(value.scale)},
            {"lod_mode", std::move(lod_mode_text)},
            {"lod", static_cast<std::uint64_t>(value.lod)},
            {"textures", value.textures},
            {"texture_format", std::move(texture_format_text)},
            {"quality", std::move(quality_text)},
            {"mip", static_cast<std::uint64_t>(value.image.mip)},
            {"allow_missing_textures", value.allow_missing_textures},
            {"allow_reference_pose", value.allow_reference_pose},
            {"dependency_selections", std::move(dependencies)}};
        return true;
    }
    namespace detail {
        SettingsSchema OptionTraits<ModelConfiguration>::schema(std::string_view format) {
            SettingsSchema result;
            auto &fields = result.fields;
            fields.push_back(field("scale",
                localization::message("message.configuration.coordinate_scale"),
                localization::message("message.configuration.geometry"),
                FieldType::real,
                1.0,
                .000001,
                1000000));
            fields.push_back(choices("lod_mode",
                "LOD",
                localization::message("message.configuration.geometry"),
                {{"highest", localization::message("message.configuration.highest")},
                    {"one", localization::message("message.configuration.specific")},
                    {"all", localization::message("message.configuration.all")}},
                "highest"));
            fields.push_back(visible(field("lod",
                                         localization::message("message.configuration.lod_level"),
                                         localization::message("message.configuration.geometry"),
                                         FieldType::integer,
                                         0,
                                         0,
                                         31),
                "lod_mode",
                "one"));
            if (format != "cast" && format != "blend" && format != "qcue") {
                fields.push_back(field("allow_reference_pose",
                    localization::message("message.configuration.allow_reference_pose"),
                    localization::message("message.configuration.geometry"),
                    FieldType::boolean,
                    false));
            }
            texture_fields(fields);
            dependency_field(fields);
            return result;
        }
        bool OptionTraits<ModelConfiguration>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            auto current = source;
            // 版本 1 的历史 CAST 配置可能包含已移除的选项。核验原值后丢弃，保存时只写当前字段。
            if ((format == "cast" || format == "blend" || format == "qcue") && current.is_object()) {
                auto &object = current.get_object();
                const auto mode = object.find("deformation_mode");
                const auto reference_pose = object.find("allow_reference_pose");
                if (format == "cast" && mode != object.end()) {
                    if (reference_pose != object.end()) {
                        operation_failure = {"invalid_export",
                            localization::message("message.configuration.conflicting_deformation_options")};
                        return false;
                    }
                    const auto value =
                        mode->second.is_string() ? std::string_view{mode->second.get_string()} : std::string_view{};
                    if (value != "strict" && value != "linear_compatibility" && value != "reference_pose") {
                        operation_failure = {"invalid_export",
                            localization::message(
                                "message.configuration.type_or_value_out_of_range", {"deformation_mode"})};
                        return false;
                    }
                    object.erase(mode);
                } else if (reference_pose != object.end()) {
                    if (!reference_pose->second.is_boolean()) {
                        operation_failure = {"invalid_export",
                            localization::message("message.configuration.type_or_value_out_of_range",
                                {localization::message("message.configuration.allow_reference_pose")})};
                        return false;
                    }
                    object.erase(reference_pose);
                }
            }
            SettingsValue values;
            if (!option_values(schema(format), current, version, values, operation_failure)) {
                return false;
            }
            ModelConfiguration result;
            if (!decode_dependencies(
                    values["dependency_selections"], result.dependency_selections, operation_failure)) {
                return false;
            }
            result.scale = values["scale"].as<float>();
            const auto lod = values["lod_mode"].get<std::string>();
            result.lod_mode = lod == "highest" ? LodMode::highest : lod == "one" ? LodMode::one : LodMode::all;
            result.lod = values["lod"].as<std::uint32_t>();
            result.textures = values["textures"].get<bool>();
            result.texture_format =
                values["texture_format"].get_string() == "png" ? TextureFormat::png : TextureFormat::dds;
            result.allow_missing_textures = values["allow_missing_textures"].get<bool>();
            result.allow_reference_pose =
                format != "cast" && format != "blend" && format != "qcue" && values["allow_reference_pose"].get<bool>();
            ImageConfiguration image;
            const auto q = values["quality"].get<std::string>();
            image.quality = q == "local_highest" ? ImageQuality::local_highest
                : q == "highest"                 ? ImageQuality::highest
                                                 : ImageQuality::mip;
            image.mip = values["mip"].as<std::uint32_t>();
            result.image = image;
            operation_output = owned_options(result, schema(format));
            return true;
        }
        bool OptionTraits<ModelConfiguration>::validate(const ModelConfiguration &value,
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
            return dependency_identities(value.dependency_selections, sample, operation_failure);
        }
    }
}
