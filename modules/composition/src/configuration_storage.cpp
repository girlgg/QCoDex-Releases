#include "asset_ref_json.hpp"
#include <qcodex/composition/configuration.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/path.hpp>

template<> struct glz::meta<qcodex::composition::ModelSource> {
    static constexpr std::string_view tag = "source_type";
    static constexpr auto ids = std::array{"model", "character", "weapon", "weapon_configuration"};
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
