#include "common.hpp"
namespace qcodex::exporting {
    using namespace detail;
    bool AnimationConfiguration::values(
        SettingsValue &operation_output, diagnostics::Failure &operation_failure) const {
        const auto &value = *this;
        SettingsValue bound_model;
        if (value.bind_model) {
            SettingsValue ref;
            if (!detail::reference(*value.bind_model, ref, operation_failure)) {
                return false;
            }
            bound_model = std::move(ref);
        }
        operation_output = SettingsValue{
            {"scale", value.scale == .000001f ? .000001 : double(value.scale)}, {"bind_model", bound_model}};
        return true;
    }
    namespace detail {
        SettingsSchema OptionTraits<AnimationConfiguration>::schema(std::string_view format) {
            SettingsSchema result;
            auto &fields = result.fields;
            fields.push_back(field("scale",
                localization::message("message.configuration.coordinate_scale"),
                localization::message("message.configuration.geometry"),
                FieldType::real,
                1.0,
                .000001,
                1000000));
            auto f = field("bind_model",
                localization::message("message.configuration.binding_model"),
                localization::message("ui.Main.animation"),
                FieldType::asset_reference,
                nullptr);
            f.asset_contract = "qcodex.model";
            f.optional = true;
            f.description = localization::message(
                "message.configuration.select_a_model_asset_display_names_and_fuzzy_lookup_are_not_accepted");
            fields.push_back(std::move(f));
            result.page_id = "builtin.animation-settings";
            return result;
        }
        bool OptionTraits<AnimationConfiguration>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            SettingsValue values;
            if (!option_values(schema(format), source, version, values, operation_failure)) {
                return false;
            }
            AnimationConfiguration result;
            result.scale = values["scale"].as<float>();
            if (!values["bind_model"].is_null()) {
                qcodex::asset::AssetRef ref;
                if (!detail::decode_reference(values["bind_model"], ref, operation_failure)) {
                    return false;
                }
                result.bind_model = std::move(ref);
            }
            operation_output = owned_options(result, schema(format));
            return true;
        }
        bool OptionTraits<AnimationConfiguration>::validate(const AnimationConfiguration &value,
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
            if (value.bind_model && value.bind_model->identity != sample.identity) {
                operation_failure = diagnostics::Failure{"identity_mismatch",
                    localization::message(
                        "message.configuration.binding_model_and_export_source_have_different_game_identities")};
                return false;
            }
            return true;
        }
        SettingsSchema OptionTraits<BoundAnimationOptions>::schema(std::string_view format) {
            return OptionTraits<AnimationConfiguration>::schema(format);
        }
        bool OptionTraits<BoundAnimationOptions>::parse(const SettingsValue &source,
            std::uint32_t version,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure) {
            Options parsed;
            if (!OptionTraits<AnimationConfiguration>::parse(source, version, format, parsed, operation_failure)) {
                return false;
            }
            BoundAnimationOptions options;
            static_cast<AnimationConfiguration &>(options) = parsed.get<AnimationConfiguration>();
            operation_output = owned_options(options, schema(format));
            return true;
        }
        bool OptionTraits<BoundAnimationOptions>::validate(const BoundAnimationOptions &options,
            const asset::AssetRef &sample,
            std::string_view format,
            diagnostics::Failure &operation_failure) {
            if (!OptionTraits<AnimationConfiguration>::validate(options, sample, format, operation_failure)) {
                return false;
            }

            if (!options.bind_model) {
                operation_failure = diagnostics::Failure{"animation_bind_required",
                    localization::message("message.service.fbx_gltf_animation_requires_an_explicit_binding_model")};
                return false;
            }
            return true;
        }

    }
}
