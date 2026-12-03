#include <qcodex/composition/configuration.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/path.hpp>

template<> struct glz::meta<qcodex::composition::ModelSource> {
    static constexpr std::string_view tag = "source_type";
    static constexpr auto ids = std::array{"model", "character", "weapon", "weapon_configuration"};
};
template<> struct glz::meta<qcodex::asset::AssetRef> {
    using T = qcodex::asset::AssetRef;
    static constexpr auto read_path = [](T &value, const std::string &text, glz::context &context) {
        qcodex::diagnostics::Failure failure;
        if (!qcodex::io::decode_path(text, value.source_path, failure)) {
            context.error = glz::error_code::syntax_error;
        }
    };
    static constexpr auto write_path = [](const T &value) {
        const auto text = value.source_path.generic_u8string();
        return std::string(reinterpret_cast<const char *>(text.data()), text.size());
    };
    static constexpr auto value = glz::object("identity",
        &T::identity,
        "adapter_revision",
        &T::adapter_revision,
        "reader_revision",
        &T::reader_revision,
        "catalog_id",
        &T::catalog_id,
        "source_id",
        &T::source_id,
        "asset_id",
        &T::asset_id,
        "source_generation",
        qcodex::serialization::IntegerField<&T::source_generation>::value,
        "ordinal",
        qcodex::serialization::IntegerField<&T::ordinal>::value,
        "source_path",
        glz::custom<read_path, write_path>,
        "source_revision",
        &T::source_revision,
        "type_id",
        &T::type_id,
        "source_observation",
        &T::source_observation,
        "native_key",
        &T::native_key,
        "payload",
        &T::payload,
        "object_key",
        &T::object_key);
};
namespace qcodex::composition {
    namespace {
        bool valid(const ModelConfiguration &value, diagnostics::Failure &failure) {
            if (value.version != 1 || value.id.empty() || value.name.empty() || value.registration.empty() ||
                value.inputs.empty() || value.base >= value.inputs.size() ||
                static_cast<unsigned>(value.playback_mode) >
                    static_cast<unsigned>(asset::AnimPlaybackMode::relative_rotation) ||
                value.animation_scope && *value.animation_scope >= value.inputs.size()) {
                failure = {"invalid_model_configuration", "模型配置的版本、名称、来源或基础模型无效"};
                return false;
            }
            for (std::size_t n = 0; n < value.inputs.size(); ++n) {
                const auto &input = value.inputs[n];
                if (!validate_source(input.selection, failure)) {
                    return false;
                }
                if (input.references.empty() ||
                    (input.parent && (*input.parent >= value.inputs.size() || *input.parent == n)) ||
                    (input.parent_anchor && (!input.parent || input.parent_anchor->empty()))) {
                    failure = {"invalid_model_configuration", "模型配置缺少完整来源，或父模型选择无效"};
                    return false;
                }
                for (const auto &ref : input.references) {
                    if (ref.identity != value.identity || ref.asset_id.empty() || ref.source_id.empty() ||
                        ref.reader_revision.empty() || ref.source_revision.empty()) {
                        failure = {"invalid_model_configuration", "模型配置的完整资产引用无效"};
                        return false;
                    }
                }
            }
            return true;
        }
    }
    bool encode_configuration(const ModelConfiguration &value, std::string &output, diagnostics::Failure &failure) {
        if (!valid(value, failure)) {
            return false;
        }
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, output)) {
            failure = {"configuration_encode_failed", glz::format_error(error, output)};
            return false;
        }
        return true;
    }
    bool decode_configuration(std::string_view text, ModelConfiguration &output, diagnostics::Failure &failure) {
        ModelConfiguration value;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(value, text)) {
            failure = {"configuration_decode_failed", glz::format_error(error, text)};
            return false;
        }
        if (!valid(value, failure)) {
            return false;
        }
        output = std::move(value);
        return true;
    }
}
