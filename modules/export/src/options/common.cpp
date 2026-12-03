#include "common.hpp"
#include <cmath>
namespace qcodex::exporting::detail {
    Field field(std::string key,
        localization::Text label,
        localization::Text group,
        FieldType type,
        SettingsValue value,
        double minimum,
        double maximum) {
        Field f;
        f.key = std::move(key);
        f.label = std::move(label);
        f.group = std::move(group);
        f.type = type;
        f.default_value = std::move(value);
        f.minimum = minimum;
        f.maximum = maximum;
        return f;
    }
    Field choices(std::string key,
        localization::Text label,
        localization::Text group,
        std::vector<Choice> values,
        std::string value) {
        auto f = field(std::move(key), std::move(label), std::move(group), FieldType::choice, std::move(value));
        f.choices = std::move(values);
        return f;
    }
    Field visible(Field f, std::string key, SettingsValue value) {
        f.visible_when = Visibility{std::move(key), std::move(value)};
        return f;
    }
    void quality_fields(std::vector<Field> &fields) {
        fields.push_back(choices("quality",
            qcodex::localization::message("message.configuration.image_quality"),
            qcodex::localization::message("message.material-inspector.image"),
            {{"local_highest", qcodex::localization::message("message.configuration.highest_local_quality")},
                {"highest",
                    qcodex::localization::message("message.configuration.highest_quality_may_require_downloading")},
                {"mip", qcodex::localization::message("message.configuration.specific_mip")}},
            "local_highest"));
        fields.push_back(visible(field("mip",
                                     qcodex::localization::message("message.configuration.mip_level"),
                                     qcodex::localization::message("message.material-inspector.image"),
                                     FieldType::integer,
                                     0,
                                     0,
                                     31),
            "quality",
            "mip"));
    }
    void texture_fields(std::vector<Field> &fields) {
        fields.push_back(field("textures",
            qcodex::localization::message("message.configuration.include_textures"),
            qcodex::localization::message("message.material-inspector.image"),
            FieldType::boolean,
            true));
        fields.push_back(visible(choices("texture_format",
                                     qcodex::localization::message("message.configuration.texture_encoding"),
                                     qcodex::localization::message("message.material-inspector.image"),
                                     {{"png", "PNG"}, {"dds", "DDS"}},
                                     "png"),
            "textures",
            true));
        fields.push_back(
            visible(field("allow_missing_textures",
                        qcodex::localization::message("message.configuration.allow_missing_optional_textures"),
                        qcodex::localization::message("message.material-inspector.image"),
                        FieldType::boolean,
                        false),
                "textures",
                true));
        quality_fields(fields);
    }
    void dependency_field(std::vector<Field> &fields) {
        auto input = field("dependency_selections", "模型依赖来源", "Geometry", FieldType::object, nullptr);
        input.optional = true;
        input.description = "含 assets 数组的对象；每项必须是完整来源引用，同一原生依赖键只能选择一个实际定义。";
        fields.push_back(std::move(input));
    }
    bool dependency_values(
        std::span<const asset::AssetRef> sources, SettingsValue &output, diagnostics::Failure &failure) {
        if (sources.empty()) {
            output = nullptr;
            return true;
        }
        SettingsValue assets = SettingsValue::array_t{};
        for (const auto &source : sources) {
            SettingsValue value;
            if (!reference(source, value, failure)) {
                return false;
            }
            assets.get_array().push_back(std::move(value));
        }
        output = SettingsValue{{"assets", std::move(assets)}};
        return true;
    }
    bool decode_dependencies(
        const SettingsValue &value, std::vector<asset::AssetRef> &output, diagnostics::Failure &failure) {
        if (value.is_null()) {
            output.clear();
            return true;
        }
        if (!value.is_object() || value.get_object().size() != 1 || !value.get_object().contains("assets") ||
            !value.at("assets").is_array()) {
            failure = {"invalid_export", "dependency_selections requires an object containing only an assets array"};
            return false;
        }
        std::vector<asset::AssetRef> sources;
        for (const auto &entry : value.at("assets").get_array()) {
            asset::AssetRef source;
            if (!decode_reference(entry, source, failure)) {
                return false;
            }
            sources.push_back(std::move(source));
        }
        output = std::move(sources);
        return true;
    }
    bool dependency_identities(
        std::span<const asset::AssetRef> sources, const asset::AssetRef &sample, diagnostics::Failure &failure) {
        for (const auto &source : sources) {
            if (source.identity != sample.identity) {
                failure = {"identity_mismatch", "Model dependency and export source have different format identities"};
                return false;
            }
        }
        return true;
    }
    bool asset_value(const SettingsValue &value, diagnostics::Failure &failure) {
        asset::AssetRef reference;
        return decode_reference(value, reference, failure);
    }
    bool option_values(const SettingsSchema &schema,
        const SettingsValue &source,
        std::uint32_t version,
        SettingsValue &operation_output,
        diagnostics::Failure &operation_failure) {
        if (version != schema.version || !source.is_object()) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.configuration.invalid_export_configuration_version_or_object")};
            return false;
        }
        SettingsValue values = SettingsValue::object_t{};
        for (const auto &[key, value] : source.get_object()) {
            if (std::ranges::find(schema.fields, key, &Field::key) == schema.fields.end()) {
                operation_failure = diagnostics::Failure{"invalid_export",
                    qcodex::localization::message("message.configuration.unknown_export_field", {key})};
                return false;
            }
        }
        for (const auto &f : schema.fields) {
            const auto at = source.get_object().find(f.key);
            const auto value = at == source.get_object().end() ? f.default_value : at->second;
            bool valid = false;
            if (value.is_null() && f.optional) {
                valid = true;
            } else {
                switch (f.type) {
                case FieldType::boolean: {
                    valid = value.is_boolean();
                    break;
                }
                case FieldType::integer: {
                    std::int64_t number = 0;
                    valid =
                        serialization::read_integer_value(value, number) && number >= f.minimum && number <= f.maximum;
                    break;
                }
                case FieldType::real: {
                    if (value.is_number()) {
                        const auto number = value.as<double>();
                        valid = std::isfinite(number) && number >= f.minimum && number <= f.maximum;
                    }
                    break;
                }
                case FieldType::choice: {
                    valid = value.is_string() && std::ranges::any_of(f.choices, [&](const auto &choice) {
                        return choice.value == value.get_string();
                    });
                    break;
                }
                case FieldType::asset_reference: {
                    if (!value.is_null()) {
                        if (!asset_value(value, operation_failure)) {
                            return false;
                        }

                        valid = true;
                    }
                    break;
                }
                case FieldType::object: {
                    valid = value.is_object();
                    break;
                }
                }
            }
            if (!valid) {
                operation_failure = diagnostics::Failure{"invalid_export",
                    qcodex::localization::message("message.configuration.type_or_value_out_of_range", {f.label})};
                return false;
            }
            values[f.key] = value;
        }
        operation_output = std::move(values);
        return true;
    }
}
