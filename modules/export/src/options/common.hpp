#pragma once
#include <qcodex/localization/message.hpp>
#include "../codec.hpp"
namespace qcodex::exporting::detail {
    Field field(std::string,
        localization::Text,
        localization::Text,
        FieldType,
        SettingsValue,
        double minimum = 0,
        double maximum = 0);
    Field choices(std::string, localization::Text, localization::Text, std::vector<Choice>, std::string);
    Field visible(Field, std::string, SettingsValue);
    void quality_fields(std::vector<Field> &);
    void texture_fields(std::vector<Field> &);
    /// @brief 为模型拥有的完整依赖选择添加结构化参数，不解释提供方私有键。
    void dependency_field(std::vector<Field> &);
    bool dependency_values(std::span<const asset::AssetRef>, SettingsValue &, diagnostics::Failure &);
    bool decode_dependencies(const SettingsValue &, std::vector<asset::AssetRef> &, diagnostics::Failure &);
    bool dependency_identities(std::span<const asset::AssetRef>, const asset::AssetRef &, diagnostics::Failure &);
    bool option_values(const SettingsSchema &,
        const SettingsValue &,
        std::uint32_t,
        SettingsValue &operation_output,
        diagnostics::Failure &operation_failure);
    template<class T> Options owned_options(T value, const SettingsSchema &schema) {
        std::vector<std::string> fields;
        for (const auto &field : schema.fields) {
            fields.push_back(field.key);
        }
        return Options(std::move(value)).with_fields(std::move(fields));
    }
    template<class T> struct OptionTraits;
    template<> struct OptionTraits<PngExportOptions> {
        static SettingsSchema schema(std::string_view);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const PngExportOptions &,
            const asset::AssetRef &,
            std::string_view,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<DdsExportOptions> {
        static SettingsSchema schema(std::string_view);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const DdsExportOptions &,
            const asset::AssetRef &,
            std::string_view,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<ModelConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const ModelConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<AnimationConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const AnimationConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<BoundAnimationOptions> {
        static SettingsSchema schema(std::string_view);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const BoundAnimationOptions &,
            const asset::AssetRef &,
            std::string_view,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<AudioConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const AudioConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<NativeConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const NativeConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<TextConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const TextConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<StructuredConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const StructuredConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<BinaryConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const BinaryConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
    template<> struct OptionTraits<MaterialConfiguration> {
        static SettingsSchema schema(std::string_view format);
        static bool parse(const SettingsValue &,
            std::uint32_t,
            std::string_view format,
            Options &operation_output,
            diagnostics::Failure &operation_failure);
        static bool validate(const MaterialConfiguration &,
            const asset::AssetRef &,
            std::string_view format,
            diagnostics::Failure &operation_failure);
    };
}
