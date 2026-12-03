#include "document_codec.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
namespace qcodex::sequence::storage {
    struct ReferenceIdentity {
        std::string provider, family, version;
    };
    struct ProjectIdentity {
        std::string provider, family, format_version;
    };
    /// @brief 工程内的提供方载荷；bytes 保持既有 JSON 数字数组，不解释私有内容。
    struct Payload {
        std::string provider, format;
        std::uint32_t version = 0;
        std::vector<std::uint8_t> bytes;
    };
    /// @brief 持久完整引用；path 经 IO UTF-8 边界转换，数值标识不经浮点值。
    struct Reference {
        ReferenceIdentity identity;
        std::string adapter, reader, catalog, source, asset;
        std::uint64_t generation = 0, ordinal = 0;
        std::string path, revision, type;
        std::optional<std::string> observation, key, object;
        Payload payload;
    };
    struct NativeSource {
        std::string asset;
        std::uint32_t lod = 0;
        std::string kind = "model";
    };
    struct CharacterSource {
        std::string skin, roster_input_sha256, head, body, name;
        bool variant = false;
        std::uint32_t lod = 0;
        std::optional<Reference> root, head_ref, body_ref, auxiliary_ref;
        std::string kind = "character";
    };
    struct WeaponSelection {
        std::string blueprint, roster_input_sha256, name;
        std::vector<std::string> models, mount_tags;
        Payload assembly_source;
        std::optional<Reference> root;
        std::vector<Reference> model_references;
    };
    struct WeaponSource {
        WeaponSelection base;
        std::string kind = "weapon";
    };
    struct WeaponConfigurationSource {
        WeaponSelection base;
        std::vector<composition::WeaponSlotSelection> selections;
        std::string kind = "weapon_configuration";
        std::optional<bool> viewmodel, dual_wield;
    };
    /// @brief source.kind 显式选择的四种持久结构，不按缺省字段猜测来源类别。
    using Source = std::variant<NativeSource, CharacterSource, WeaponSource, WeaponConfigurationSource>;
    struct Object {
        std::uint64_t id = 0;
        std::string label;
        Source source;
        asset::Vec3 translation{};
        asset::Vec4 rotation{};
        std::optional<Mount> mount;
        std::optional<std::vector<PlacementKey>> placement_keys;
    };
    struct Clip : sequence::Clip {
        std::string playback_mode;
    };
    struct Track : sequence::Track {
        std::string playback_mode;
    };
    struct Project {
        std::uint32_t version = 6;
        ProjectIdentity identity;
        std::string resource_id;
        std::vector<Object> objects;
        std::vector<Clip> clips;
        std::optional<std::vector<sequence::CameraKey>> camera_keys;
        std::optional<std::vector<Track>> tracks;
        std::optional<bool> camera_scene_space;
        std::optional<std::vector<TwoBoneIk>> two_bone_ik;
    };
    /// @brief qcodex.animation/6 候选；解析及领域校验全部成功后才发布 Document。
    struct Document {
        std::string schema, id, name;
        Project project;
    };
}
template<> struct glz::meta<qcodex::sequence::storage::Source> {
    static constexpr std::string_view tag = "kind";
    static constexpr auto ids = std::array{"model", "character", "weapon", "weapon_configuration"};
};

template<> struct glz::meta<qcodex::sequence::storage::Payload> {
    using T = qcodex::sequence::storage::Payload;
    static constexpr auto read_bytes =
        [](T &document, const std::vector<glz::raw_json_view> &tokens, glz::context &context) {
        std::vector<std::uint8_t> bytes;
        bytes.reserve(tokens.size());
        for (const auto token : tokens) {
            std::int64_t number;
            if (!qcodex::serialization::read_integer(token, number, context)) {
                return;
            }
            if (number < 0 || number > UINT8_MAX) {
                context.error = glz::error_code::parse_number_failure;
                return;
            }
            bytes.push_back(static_cast<std::uint8_t>(number));
        }
        document.bytes = std::move(bytes);
    };
    static constexpr auto value = glz::object("bytes",
        glz::custom<read_bytes, &T::bytes>,
        "format",
        &T::format,
        "provider",
        &T::provider,
        "version",
        qcodex::serialization::IntegerField<&T::version>::value);
};

template<> struct glz::meta<qcodex::sequence::storage::Reference> {
    using T = qcodex::sequence::storage::Reference;
    static constexpr auto value = glz::object("adapter",
        &T::adapter,
        "asset",
        &T::asset,
        "catalog",
        &T::catalog,
        "generation",
        qcodex::serialization::IntegerField<&T::generation>::value,
        "identity",
        &T::identity,
        "key",
        &T::key,
        "object",
        &T::object,
        "observation",
        &T::observation,
        "ordinal",
        qcodex::serialization::IntegerField<&T::ordinal>::value,
        "path",
        &T::path,
        "payload",
        &T::payload,
        "reader",
        &T::reader,
        "revision",
        &T::revision,
        "source",
        &T::source,
        "type",
        &T::type);
};

template<> struct glz::meta<qcodex::sequence::storage::NativeSource> {
    using T = qcodex::sequence::storage::NativeSource;
    static constexpr auto value =
        glz::object("asset", &T::asset, "kind", &T::kind, "lod", qcodex::serialization::IntegerField<&T::lod>::value);
};

template<> struct glz::meta<qcodex::sequence::storage::CharacterSource> {
    using T = qcodex::sequence::storage::CharacterSource;
    static constexpr auto value = glz::object("auxiliary_ref",
        &T::auxiliary_ref,
        "body",
        &T::body,
        "body_ref",
        &T::body_ref,
        "head",
        &T::head,
        "head_ref",
        &T::head_ref,
        "kind",
        &T::kind,
        "lod",
        qcodex::serialization::IntegerField<&T::lod>::value,
        "name",
        &T::name,
        "root",
        &T::root,
        "roster_input_sha256",
        &T::roster_input_sha256,
        "skin",
        &T::skin,
        "variant",
        &T::variant);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "root" && key != "head_ref" && key != "body_ref" && key != "auxiliary_ref";
    }
};

template<> struct glz::meta<qcodex::sequence::storage::WeaponSelection> {
    using T = qcodex::sequence::storage::WeaponSelection;
    static constexpr auto value = glz::object("assembly_source",
        &T::assembly_source,
        "blueprint",
        &T::blueprint,
        "model_references",
        &T::model_references,
        "models",
        &T::models,
        "mount_tags",
        &T::mount_tags,
        "name",
        &T::name,
        "root",
        &T::root,
        "roster_input_sha256",
        &T::roster_input_sha256);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "root" && key != "model_references";
    }
};

// kind 同时作为变体判别字段和必需成员，禁止仅凭其它键推断缺失的来源种类。
template<> struct glz::meta<qcodex::sequence::storage::WeaponSource> {
    using T = qcodex::sequence::storage::WeaponSource;
    static constexpr auto value = glz::object("base", &T::base, "kind", &T::kind);
};
template<> struct glz::meta<qcodex::sequence::storage::WeaponConfigurationSource> {
    using T = qcodex::sequence::storage::WeaponConfigurationSource;
    static constexpr auto value = glz::object("base",
        &T::base,
        "kind",
        &T::kind,
        "selections",
        &T::selections,
        "viewmodel",
        &T::viewmodel,
        "dual_wield",
        &T::dual_wield);
};

template<> struct glz::meta<qcodex::sequence::PlacementKey> {
    using T = qcodex::sequence::PlacementKey;
    static constexpr auto value = glz::object("offset", &T::offset, "time", &T::time);
};

template<> struct glz::meta<qcodex::sequence::storage::Object> {
    using T = qcodex::sequence::storage::Object;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "placement_keys";
    }
    static constexpr auto value = glz::object("id",
        qcodex::serialization::IntegerField<&T::id>::value,
        "label",
        &T::label,
        "mount",
        &T::mount,
        "placement_keys",
        &T::placement_keys,
        "rotation",
        &T::rotation,
        "source",
        &T::source,
        "translation",
        &T::translation);
};

template<> struct glz::meta<qcodex::sequence::EventWeight> {
    using T = qcodex::sequence::EventWeight;
    static constexpr auto value = glz::object("source_clip",
        qcodex::serialization::IntegerField<&T::source_clip>::value,
        "markers",
        &T::markers);
};

template<> struct glz::meta<qcodex::sequence::EventSample> {
    using T = qcodex::sequence::EventSample;
    static constexpr auto value = glz::object("source_clip",
        qcodex::serialization::IntegerField<&T::source_clip>::value,
        "marker",
        &T::marker,
        "phases",
        &T::phases);
};

template<> struct glz::meta<qcodex::sequence::IkTarget> {
    using T = qcodex::sequence::IkTarget;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "markers";
    }
    static constexpr auto value = glz::object("object",
        qcodex::serialization::IntegerField<&T::object>::value,
        "bone",
        &T::bone,
        "weight",
        &T::weight,
        "markers",
        &T::markers);
};

template<> struct glz::meta<qcodex::sequence::TwoBoneIk> {
    using T = qcodex::sequence::TwoBoneIk;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "world_pins";
    }
    static constexpr auto value = glz::object("object",
        qcodex::serialization::IntegerField<&T::object>::value,
        "source_clip",
        qcodex::serialization::IntegerField<&T::source_clip>::value,
        "chain",
        &T::chain,
        "targets",
        &T::targets,
        "world_pins",
        &T::world_pins);
};

template<> struct glz::meta<qcodex::sequence::BindingPreference> {
    using T = qcodex::sequence::BindingPreference;
    static constexpr auto value =
        glz::object("object", qcodex::serialization::IntegerField<&T::object>::value, "scope", &T::scope);
};

template<> struct glz::meta<qcodex::sequence::VisibilityMarker> {
    using T = qcodex::sequence::VisibilityMarker;
    static constexpr auto value = glz::object("marker", &T::marker, "visible", &T::visible);
};

template<> struct glz::meta<qcodex::sequence::BoneVisibility> {
    using T = qcodex::sequence::BoneVisibility;
    static constexpr auto value = glz::object("object",
        qcodex::serialization::IntegerField<&T::object>::value,
        "bone",
        &T::bone,
        "initially_visible",
        &T::initially_visible,
        "markers",
        &T::markers);
};

template<> struct glz::meta<qcodex::sequence::storage::Clip> {
    using T = qcodex::sequence::storage::Clip;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "track" && key != "event_weight" && key != "event_sample" && key != "binding_preference" &&
            key != "bone_visibility" && key != "event_audio";
    }
    static constexpr auto value = glz::object("animation",
        &T::animation,
        "binding_preference",
        &T::binding_preference,
        "bone_mask",
        &T::bone_mask,
        "bone_visibility",
        &T::bone_visibility,
        "content_revision",
        &T::content_revision,
        "duration",
        &T::duration,
        "event_weight",
        &T::event_weight,
        "event_sample",
        &T::event_sample,
        "event_audio",
        &T::event_audio,
        "id",
        qcodex::serialization::IntegerField<&T::id>::value,
        "label",
        &T::label,
        "looping",
        &T::looping,
        "mode",
        &T::playback_mode,
        "muted",
        &T::muted,
        "object",
        qcodex::serialization::IntegerField<&T::object>::value,
        "scope",
        &T::scope,
        "solo",
        &T::solo,
        "source_in",
        &T::source_in,
        "speed",
        &T::speed,
        "start",
        &T::start,
        "track",
        qcodex::serialization::IntegerField<&T::track>::value,
        "weight",
        &T::weight,
        "weight_keys",
        &T::weight_keys);
};

template<> struct glz::meta<qcodex::sequence::storage::Track> {
    using T = qcodex::sequence::storage::Track;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "blend_input" && key != "blend_position";
    }
    static constexpr auto value = glz::object("id",
        qcodex::serialization::IntegerField<&T::id>::value,
        "object",
        qcodex::serialization::IntegerField<&T::object>::value,
        "parent",
        qcodex::serialization::IntegerField<&T::parent>::value,
        "label",
        &T::label,
        "mode",
        &T::playback_mode,
        "weight",
        &T::weight,
        "muted",
        &T::muted,
        "bone_mask",
        &T::bone_mask,
        "blend_input",
        &T::blend_input,
        "blend_position",
        &T::blend_position);
};

template<> struct glz::meta<qcodex::sequence::CameraKey> {
    using T = qcodex::sequence::CameraKey;
    static constexpr auto value = glz::object("position", &T::position, "rotation", &T::rotation, "time", &T::time);
};

template<> struct glz::meta<qcodex::sequence::storage::Project> {
    using T = qcodex::sequence::storage::Project;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "camera_keys" && key != "camera_scene_space" && key != "tracks" && key != "two_bone_ik";
    }
    static constexpr auto value = glz::object("camera_keys",
        &T::camera_keys,
        "camera_scene_space",
        &T::camera_scene_space,
        "clips",
        &T::clips,
        "identity",
        &T::identity,
        "objects",
        &T::objects,
        "resource_id",
        &T::resource_id,
        "tracks",
        &T::tracks,
        "two_bone_ik",
        &T::two_bone_ik,
        "version",
        qcodex::serialization::IntegerField<&T::version>::value);
};

template<> struct glz::meta<qcodex::sequence::Mount> {
    using T = qcodex::sequence::Mount;
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "driven_root";
    }
    static constexpr auto value = glz::object("bone",
        &T::bone,
        "parent",
        qcodex::serialization::IntegerField<&T::parent>::value,
        "scope",
        &T::scope,
        "driven_root",
        &T::driven_root);
};

template<> struct glz::meta<qcodex::sequence::storage::ReferenceIdentity> {
    using T = qcodex::sequence::storage::ReferenceIdentity;
    static constexpr auto value = glz::object("family", &T::family, "provider", &T::provider, "version", &T::version);
};

template<> struct glz::meta<qcodex::sequence::storage::ProjectIdentity> {
    using T = qcodex::sequence::storage::ProjectIdentity;
    static constexpr auto value =
        glz::object("family", &T::family, "format_version", &T::format_version, "provider", &T::provider);
};

template<> struct glz::meta<qcodex::sequence::storage::Document> {
    using T = qcodex::sequence::storage::Document;
    static constexpr auto value =
        glz::object("id", &T::id, "name", &T::name, "project", &T::project, "schema", &T::schema);
};

namespace qcodex::sequence::detail {
    diagnostics::Failure invalid(localization::Text message) {
        return {"invalid_animation_document", std::move(message)};
    }
    bool id_valid(std::string_view id, diagnostics::Failure &operation_failure) {
        if (!id.starts_with("sequence-") || id.size() != 41 || std::ranges::any_of(id.substr(9), [](char c) {
            return !(c >= '0' && c <= '9' || c >= 'a' && c <= 'f');
        })) {
            operation_failure = invalid(localization::message("message.library.invalid_animation_document_id"));
            return false;
        }
        return true;
    }

    bool space(wchar_t c) {
        return c >= 9 && c <= 13 || c == 32 || c == 0x85 || c == 0xa0 || c == 0x1680 || c >= 0x2000 && c <= 0x200a ||
            c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
    }

    bool name(std::string_view text, std::string &operation_output, diagnostics::Failure &operation_failure) {
        std::wstring value;
        if (!io::decode_utf8(text, value, operation_failure)) {
            return false;
        }
        for (const auto c : value) {
            if (c < 32 || (c >= 127 && c <= 159)) {
                operation_failure =
                    invalid(localization::message("message.library.names_cannot_contain_control_characters"));
                return false;
            }
        }
        std::size_t a = 0, b = value.size();
        while (a < b && space(value[a])) {
            ++a;
        }
        while (b > a && space(value[b - 1])) {
            --b;
        }
        value = value.substr(a, b - a);
        std::size_t count = 0;
        for (std::size_t n = 0; n < value.size(); ++n) {
            if (value[n] >= 0xd800 && value[n] <= 0xdbff) {
                ++n;
            }
            ++count;
        }
        if (!count || count > 120) {
            operation_failure =
                invalid(localization::message("message.library.names_must_contain_1_to_120_unicode_characters"));
            return false;
        }
        std::string output;
        if (!io::encode_utf16(value, output, operation_failure)) {
            return false;
        }
        operation_output = std::move(output);
        return true;
    }

    bool mode(asset::AnimPlaybackMode value, const char *&operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case asset::AnimPlaybackMode::additive: {
            operation_output = "additive";
            return true;
        }
        case asset::AnimPlaybackMode::lerp_to_target: {
            operation_output = "lerp";
            return true;
        }
        case asset::AnimPlaybackMode::relative_rotation: {
            operation_output = "relative";
            return true;
        }
        }
        operation_failure = invalid(localization::message("message.library.invalid_clip_blend_mode"));
        return false;
    }

    bool decode_mode(
        std::string_view text, asset::AnimPlaybackMode &operation_output, diagnostics::Failure &operation_failure) {
        if (text == "additive") {
            operation_output = asset::AnimPlaybackMode::additive;
            return true;
        }
        if (text == "lerp") {
            operation_output = asset::AnimPlaybackMode::lerp_to_target;
            return true;
        }
        if (text == "relative") {
            operation_output = asset::AnimPlaybackMode::relative_rotation;
            return true;
        }
        operation_failure = invalid(localization::message("message.library.invalid_clip_blend_mode"));
        return false;
    }

    storage::Payload payload(const asset::ProviderPayload &value) {
        return {value.provider_id, value.format, value.version, value.bytes};
    }
    asset::ProviderPayload payload(storage::Payload value) {
        return {std::move(value.provider), std::move(value.format), value.version, std::move(value.bytes)};
    }
    bool reference(const asset::AssetRef &value, storage::Reference &output, diagnostics::Failure &failure) {
        std::string path;
        if (!io::encode_path(value.source_path, path, failure)) {
            return false;
        }
        output = {{value.identity.provider_id, value.identity.family_id, value.identity.format_version},
            value.adapter_revision,
            value.reader_revision,
            value.catalog_id,
            value.source_id,
            value.asset_id,
            value.source_generation,
            value.ordinal,
            std::move(path),
            value.source_revision,
            value.type_id,
            value.source_observation,
            value.native_key,
            value.object_key,
            payload(value.payload)};
        return true;
    }
    bool reference(storage::Reference value, asset::AssetRef &output, diagnostics::Failure &failure) {
        asset::AssetRef result;
        result.identity = {
            std::move(value.identity.provider), std::move(value.identity.family), std::move(value.identity.version)};
        result.adapter_revision = std::move(value.adapter);
        result.reader_revision = std::move(value.reader);
        result.catalog_id = std::move(value.catalog);
        result.source_id = std::move(value.source);
        result.asset_id = std::move(value.asset);
        result.source_generation = value.generation;
        result.ordinal = value.ordinal;
        if (!io::decode_path(value.path, result.source_path, failure)) {
            return false;
        }
        result.source_revision = std::move(value.revision);
        result.type_id = std::move(value.type);
        result.source_observation = std::move(value.observation);
        result.native_key = std::move(value.key);
        result.object_key = std::move(value.object);
        result.payload = payload(std::move(value.payload));
        output = std::move(result);
        return true;
    }
    bool reference(const std::optional<asset::AssetRef> &value,
        std::optional<storage::Reference> &output,
        diagnostics::Failure &failure) {
        if (!value) {
            output.reset();
            return true;
        }
        storage::Reference result;
        if (!reference(*value, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool reference(std::optional<storage::Reference> value,
        std::optional<asset::AssetRef> &output,
        diagnostics::Failure &failure) {
        if (!value) {
            output.reset();
            return true;
        }
        asset::AssetRef result;
        if (!reference(std::move(*value), result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool weapon(
        const composition::WeaponSelection &value, storage::WeaponSelection &output, diagnostics::Failure &failure) {
        storage::WeaponSelection result{value.blueprint_identity,
            value.roster_input_sha256,
            value.display_name,
            value.model_asset_ids,
            value.mount_tags,
            payload(value.assembly_source),
            {},
            {}};
        if (!reference(value.root, result.root, failure)) {
            return false;
        }
        for (const auto &item : value.model_references) {
            storage::Reference record;
            if (!reference(item, record, failure)) {
                return false;
            }
            result.model_references.push_back(std::move(record));
        }
        output = std::move(result);
        return true;
    }
    bool weapon(storage::WeaponSelection value, composition::WeaponSelection &output, diagnostics::Failure &failure) {
        composition::WeaponSelection result{std::move(value.blueprint),
            std::move(value.roster_input_sha256),
            std::move(value.name),
            std::move(value.models),
            std::move(value.mount_tags),
            payload(std::move(value.assembly_source)),
            {},
            {}};
        if (!reference(std::move(value.root), result.root, failure)) {
            return false;
        }
        for (auto &item : value.model_references) {
            asset::AssetRef ref;
            if (!reference(std::move(item), ref, failure)) {
                return false;
            }
            result.model_references.push_back(std::move(ref));
        }
        if (!result.validate(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool encoded(const composition::ModelSource &source, storage::Source &output, diagnostics::Failure &failure) {
        return std::visit([&](const auto &value) -> bool {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, composition::NativeModelSource>) {
                output = storage::NativeSource{value.asset_id, value.lod};
            } else if constexpr (std::is_same_v<T, composition::CharacterSelection>) {
                storage::CharacterSource result{value.skin_identity,
                    value.roster_input_sha256,
                    value.head_asset_id,
                    value.body_asset_id,
                    value.display_name,
                    value.kind == composition::CharacterKind::variant,
                    value.lod,
                    {},
                    {},
                    {}};
                if (!reference(value.root, result.root, failure) || !reference(value.head, result.head_ref, failure) ||
                    !reference(value.body, result.body_ref, failure) ||
                    !reference(value.auxiliary, result.auxiliary_ref, failure)) {
                    return false;
                }
                output = std::move(result);
            } else if constexpr (std::is_same_v<T, composition::WeaponSelection>) {
                storage::WeaponSource result;
                if (!weapon(value, result.base, failure)) {
                    return false;
                }
                output = std::move(result);
            } else {
                storage::WeaponConfigurationSource result;
                if (!weapon(value.base, result.base, failure)) {
                    return false;
                }
                result.selections = value.selections;
                if (value.viewmodel) {
                    result.viewmodel = true;
                }
                result.dual_wield = value.dual_wield;
                output = std::move(result);
            }
            return true;
        }, source);
    }
    bool source(storage::Source source, composition::ModelSource &output, diagnostics::Failure &failure) {
        composition::ModelSource result;
        if (!std::visit([&](auto &value) -> bool {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, storage::NativeSource>) {
                result = composition::NativeModelSource{std::move(value.asset), value.lod};
            } else if constexpr (std::is_same_v<T, storage::CharacterSource>) {
                composition::CharacterSelection character{std::move(value.skin),
                    std::move(value.roster_input_sha256),
                    std::move(value.head),
                    std::move(value.body),
                    std::move(value.name),
                    value.variant ? composition::CharacterKind::variant : composition::CharacterKind::standard,
                    value.lod,
                    {},
                    {},
                    {}};
                if (!reference(std::move(value.root), character.root, failure) ||
                    !reference(std::move(value.head_ref), character.head, failure) ||
                    !reference(std::move(value.body_ref), character.body, failure) ||
                    !reference(std::move(value.auxiliary_ref), character.auxiliary, failure)) {
                    return false;
                }
                result = std::move(character);
            } else if constexpr (std::is_same_v<T, storage::WeaponSource>) {
                composition::WeaponSelection selected;
                if (!weapon(std::move(value.base), selected, failure)) {
                    return false;
                }
                result = std::move(selected);
            } else {
                composition::WeaponConfiguration selected;
                if (!weapon(std::move(value.base), selected.base, failure)) {
                    return false;
                }
                selected.selections = std::move(value.selections);
                selected.viewmodel = value.viewmodel.value_or(false);
                selected.dual_wield = value.dual_wield;
                result = std::move(selected);
            }
            return true;
        }, source)) {
            return false;
        }
        if (!composition::validate_source(result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool encoded(const Project &value, storage::Project &output, diagnostics::Failure &failure) {
        storage::Project result{value.version,
            {value.identity.provider_id, value.identity.family_id, value.identity.format_version},
            value.resource_id,
            {},
            {}};
        for (const auto &item : value.objects) {
            storage::Object object{
                item.id, item.label, {}, item.transform.translation, item.transform.rotation, item.mount};
            if (!item.placement_keys.empty()) {
                object.placement_keys = item.placement_keys;
            }
            if (!encoded(item.source, object.source, failure)) {
                return false;
            }
            result.objects.push_back(std::move(object));
        }
        for (const auto &item : value.clips) {
            storage::Clip clip;
            static_cast<Clip &>(clip) = item;
            const char *blend;
            if (!mode(item.mode, blend, failure)) {
                return false;
            }
            clip.playback_mode = blend;
            result.clips.push_back(std::move(clip));
        }
        if (!value.tracks.empty()) {
            auto &tracks = result.tracks.emplace();
            tracks.reserve(value.tracks.size());
            for (const auto &item : value.tracks) {
                const char *blend;
                if (!mode(item.mode, blend, failure)) {
                    return false;
                }
                tracks.push_back({item, blend});
            }
        }
        if (!value.camera_keys.empty()) {
            result.camera_keys = value.camera_keys;
            if (value.camera_scene_space) {
                result.camera_scene_space = true;
            }
        }
        if (!value.two_bone_ik.empty()) {
            result.two_bone_ik = value.two_bone_ik;
        }
        output = std::move(result);
        return true;
    }
    bool project(storage::Project value, Project &output, diagnostics::Failure &failure) {
        if (value.version != 6) {
            failure = invalid(localization::message("message.library.unsupported_project_version"));
            return false;
        }
        Project result{value.version,
            {std::move(value.identity.provider),
                std::move(value.identity.family),
                std::move(value.identity.format_version)},
            std::move(value.resource_id),
            {},
            {}};
        for (auto &item : value.objects) {
            Object object{item.id, std::move(item.label), {}, {}, std::move(item.mount)};
            object.transform.translation = item.translation;
            object.transform.rotation = item.rotation;
            if (item.placement_keys) {
                object.placement_keys = std::move(*item.placement_keys);
            }
            if (!source(std::move(item.source), object.source, failure)) {
                return false;
            }
            result.objects.push_back(std::move(object));
        }
        for (auto &item : value.clips) {
            Clip clip = std::move(static_cast<Clip &>(item));
            if (!decode_mode(item.playback_mode, clip.mode, failure)) {
                return false;
            }
            result.clips.push_back(std::move(clip));
        }
        if (value.tracks) {
            result.tracks.reserve(value.tracks->size());
            for (auto &item : *value.tracks) {
                sequence::Track track = std::move(static_cast<sequence::Track &>(item));
                if (!decode_mode(item.playback_mode, track.mode, failure)) {
                    return false;
                }
                result.tracks.push_back(std::move(track));
            }
        }
        if (value.camera_keys) {
            result.camera_keys = std::move(*value.camera_keys);
            result.camera_scene_space = !result.camera_keys.empty() && value.camera_scene_space.value_or(false);
        }
        if (value.two_bone_ik) {
            result.two_bone_ik = std::move(*value.two_bone_ik);
        }
        if (!result.validate(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool encoded(const Document &doc, storage::Document &output, diagnostics::Failure &failure) {
        if (!id_valid(doc.id, failure)) {
            return false;
        }
        std::string title;
        if (!name(doc.name, title, failure)) {
            return false;
        }
        if (title != doc.name) {
            failure =
                invalid(localization::message("message.library.document_names_cannot_start_or_end_with_whitespace"));
            return false;
        }
        if (!doc.project.validate(failure)) {
            return false;
        }
        storage::Project project;
        if (!encoded(doc.project, project, failure)) {
            return false;
        }
        output = {std::string(schema), doc.id, doc.name, std::move(project)};
        return true;
    }
    bool document(storage::Document value, Document &output, diagnostics::Failure &failure) {
        if (value.schema != schema) {
            failure = invalid(localization::message("message.library.not_a_supported_qcodex_animation_document"));
            return false;
        }
        if (value.project.version != 6) {
            failure = invalid(localization::message("message.library.document_and_project_versions_differ"));
            return false;
        }
        Document result{std::move(value.id), std::move(value.name), {}};
        if (!project(std::move(value.project), result.project, failure)) {
            return false;
        }
        if (!id_valid(result.id, failure)) {
            return false;
        }
        std::string title;
        if (!name(result.name, title, failure)) {
            return false;
        }
        if (title != result.name) {
            failure =
                invalid(localization::message("message.library.document_names_cannot_start_or_end_with_whitespace"));
            return false;
        }
        output = std::move(result);
        return true;
    }
    template<class T>
    bool serialize(const T &value, std::string &output, diagnostics::Failure &failure, int indent = -1) {
        std::string text;
        if (indent >= 0) {
            struct Pretty : serialization::JsonWriteOptions {
                constexpr Pretty() {
                    prettify = true;
                }
            };
            if (const auto error = glz::write<Pretty{}>(value, text)) {
                failure = invalid(glz::format_error(error, text));
                return false;
            }
        } else if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
            failure = invalid(glz::format_error(error, text));
            return false;
        }
        // 普通 C++ 字符串可来自业务 API，发布前保留严格 UTF-8 输出约定。
        if (const auto error = glz::validate_json(text)) {
            failure = invalid(glz::format_error(error, text));
            return false;
        }
        output = std::move(text);
        return true;
    }
    bool bytes(const Document &doc, std::string &output, diagnostics::Failure &failure) {
        storage::Document record;
        if (!encoded(doc, record, failure)) {
            return false;
        }
        std::string text;
        if (!serialize(record, text, failure, 2)) {
            return false;
        }
        if (text.size() > maximum_bytes) {
            failure =
                invalid(localization::message("message.library.animation_document_exceeds_the_original_32_mib_limit"));
            return false;
        }
        output = std::move(text);
        return true;
    }
    bool decode_document(std::string_view input, Document &output, diagnostics::Failure &failure) {
        storage::Document candidate;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(candidate, input)) {
            failure = invalid(glz::format_error(error, input));
            return false;
        }
        return document(std::move(candidate), output, failure);
    }
} // namespace qcodex::sequence::detail
namespace qcodex::sequence {
    bool parse_source(
        std::string_view value, composition::ModelSource &operation_output, diagnostics::Failure &operation_failure) {
        storage::Source candidate;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(candidate, value)) {
            operation_failure = detail::invalid(glz::format_error(error, value));
            return false;
        }
        return detail::source(std::move(candidate), operation_output, operation_failure);
    }

    bool canonical_source(
        const composition::ModelSource &value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        if (!composition::validate_source(value, operation_failure)) {
            return false;
        }

        storage::Source json;
        if (!detail::encoded(value, json, operation_failure)) {
            return false;
        }
        return detail::serialize(json, operation_output, operation_failure);
    }

    bool canonical_project(
        const Project &value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        if (!value.validate(operation_failure)) {
            return false;
        }

        storage::Project json;
        if (!detail::encoded(value, json, operation_failure)) {
            return false;
        }
        return detail::serialize(json, operation_output, operation_failure);
    }

} // namespace qcodex::sequence
