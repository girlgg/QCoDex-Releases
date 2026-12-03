#include <qcodex/localization/message.hpp>
#include "configuration.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <algorithm>
#include <array>

namespace qcodex::preview {
    namespace {
        const auto descriptors = [] {
            std::array<PreviewerDescriptor, 8> result;
            constexpr std::array kinds = {
                "model", "scene", "image", "material", "animation", "audio", "shape", "surface_set"};
            const std::array names = {qcodex::localization::message("ui.AssemblyPane.model"),
                qcodex::localization::message("message.media-previewer.scene"),
                qcodex::localization::message("message.material-inspector.image"),
                qcodex::localization::message("message.catalog-controller.material"),
                qcodex::localization::message("ui.Main.animation"),
                qcodex::localization::message("ui.AudioPane.audio"),
                qcodex::localization::message("ui.AssetType.physics_fx_shape"),
                qcodex::localization::message("ui.AssetType.model_surface_set")};
            for (std::size_t i = 0; i < result.size(); ++i) {
                result[i] = {std::string("builtin.preview.") + kinds[i],
                    1,
                    names[i],
                    qcodex::localization::message(
                        "message.media-previewer.bounded_read_only_preview_game_providers_explicitly_register_input_capabilities"),
                    {std::string("qcodex.preview.input.") + kinds[i], 1},
                    {std::string("qcodex.preview.") + kinds[i], 1},
                    std::string("builtin.view.") + (i == kinds.size() - 1 ? "shape" : kinds[i])};
            }
            return result;
        }();
    } // namespace

    void image_display_policy(asset::ImageReadOptions &options, const source::FormatIdentity &identity) {
        options.middle_slice = true;
        options.layer = 0;
        options.triangle_filter =
            identity.provider_id == "native" && identity.family_id == "fastfile" && identity.format_version == "25";
    }
    bool MediaPreviewer::read_source(const catalog::Service &catalog_service,
        const source::SourceContext &installation,
        const Request &request,
        Snapshot &snapshot,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ReadProgressSink &progress) const {
        const auto *origin = std::get_if<AssetOrigin>(&request.origin);
        if (!origin) {
            operation_failure = {"unsupported_origin", "Native preview factories require an asset origin"};
            return false;
        }
        const auto &ref = origin->asset;
        asset::StreamProgressSink stream_progress;
        asset::GeometryReadProgressSink geometry_progress;
        if (progress) {
            stream_progress = [&progress](const asset::StreamProgress &value) {
                progress(value);
            };
            geometry_progress = [&progress](const asset::GeometryReadProgress &value) {
                progress(value);
            };
        }
        if (kind == Kind::model) {
            asset::ModelReadOptions options;
            options.dependency_selections = request.dependency_selections;
            options.materials = true;
            options.inspect_materials = request.inspect_materials;
            options.image_options.max_edge = request.max_edge;
            options.image_options.rgba = true;
            options.image_options.tone_map = true;
            image_display_policy(options.image_options, ref.identity);
            options.image_options.native_mips = request.max_edge == 0;
            options.shaders = true;

            options.stream_progress = stream_progress;
            options.read_progress = geometry_progress;
            asset::ModelReadOptions configured;
            if (!model_options(configured, operation_failure, std::move(options))) {
                return false;
            }
            asset::GeometryPreviewSource source;
            if (!catalog_service.geometry_preview(
                    installation, ref, std::move(configured), source, operation_failure, stop)) {
                return false;
            }
            std::visit([&](auto &&value) {
                snapshot.source = std::move(value);
            }, std::move(source));
        } else if (kind == Kind::surface_set) {
            asset::ModelReadOptions options;
            options.stream_progress = stream_progress;
            options.read_progress = geometry_progress;
            asset::GeometryPreviewSource source;
            if (!catalog_service.geometry_preview(installation, ref, options, source, operation_failure, stop)) {
                return false;
            }
            const auto *geometry = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&source);
            if (!geometry || !*geometry || (*geometry)->asset != ref || (*geometry)->scene.meshes.empty()) {
                operation_failure = {"geometry_unavailable", "Surface set has no drawable geometry"};
                return false;
            }
            if (!(*geometry)->validate(operation_failure)) {
                return false;
            }
            snapshot.source = *geometry;
        } else if (kind == Kind::scene) {
            asset::SceneReadOptions options;
            options.materials = true;
            options.inspect_materials = request.inspect_materials;
            options.image_options.max_edge = request.max_edge;
            options.image_options.rgba = true;
            options.image_options.tone_map = true;
            image_display_policy(options.image_options, ref.identity);
            options.image_options.native_mips = request.max_edge == 0;
            options.shaders = true;

            options.stream_progress = stream_progress;
            options.read_progress = geometry_progress;
            asset::SceneReadOptions configured;
            if (!scene_options(configured, operation_failure, std::move(options))) {
                return false;
            }
            asset::GeometryPreviewSource source;
            if (!catalog_service.geometry_preview(
                    installation, ref, std::move(configured), source, operation_failure, stop)) {
                return false;
            }
            std::visit([&](auto &&value) {
                snapshot.source = std::move(value);
            }, std::move(source));
        } else if (kind == Kind::image) {
            asset::ImageReadOptions options;
            options.max_edge = request.max_edge;
            options.rgba = true;
            options.native_mips = request.max_edge == 0;
            options.tone_map = true;
            image_display_policy(options, ref.identity);

            options.stream_progress = stream_progress;
            asset::ImageReadOptions configured;
            if (!image_options(configured, operation_failure, std::move(options))) {
                return false;
            }
            std::shared_ptr<const asset::SourceImage> source;
            if (!catalog_service.image_shared(
                    installation, ref, source, operation_failure, std::move(configured), stop)) {
                return false;
            }
            snapshot.source = std::move(source);
        } else if (kind == Kind::material) {
            asset::MaterialReadOptions options;
            if (request.dependency_selections.size() > 1) {
                operation_failure = {"invalid_preview", "Material preview accepts one explicit program source"};
                return false;
            }
            if (!request.dependency_selections.empty()) {
                options.program_source = request.dependency_selections.front();
            }
            options.shaders = true;
            options.preview_instance = true;
            options.image_options.max_edge = request.max_edge;
            options.image_options.rgba = true;
            options.image_options.tone_map = true;
            image_display_policy(options.image_options, ref.identity);
            options.image_options.native_mips = request.max_edge == 0;

            options.stream_progress = stream_progress;
            asset::MaterialReadOptions configured;
            if (!material_options(configured, operation_failure, std::move(options))) {
                return false;
            }
            std::shared_ptr<const asset::SourceMaterial> source;
            if (!catalog_service.material_shared(
                    installation, ref, source, operation_failure, std::move(configured), stop)) {
                return false;
            }
            snapshot.source = std::move(source);
        } else if (kind == Kind::animation) {
            asset::AnimationReadOptions options;

            options.stream_progress = stream_progress;
            asset::AnimationReadOptions configured;
            if (!animation_options(configured, operation_failure, std::move(options))) {
                return false;
            }
            std::shared_ptr<const asset::SourceAnimation> source;
            if (!catalog_service.animation_shared(
                    installation, ref, source, operation_failure, std::move(configured), stop)) {
                return false;
            }
            snapshot.source = std::move(source);
        } else if (kind == Kind::audio) {
            const auto &locale = configuration.values.at("locale");
            const asset::AudioReadOptions options{
                locale.is_null() ? std::nullopt : std::optional(locale.as<std::uint32_t>()),
                configuration.values.at("variation").as<std::uint32_t>()};
            std::shared_ptr<const asset::SourceAudio> source;
            if (!catalog_service.audio_shared(installation, ref, source, operation_failure, stop, options)) {
                return false;
            }
            snapshot.source = std::move(source);
        } else if (kind == Kind::shape) {
            std::shared_ptr<const asset::SourceRecord> source;
            if (!catalog_service.record_shared(installation, ref, source, operation_failure, stop)) {
                return false;
            }
            if (!source->geometry_preview || source->geometry_preview->asset != ref ||
                source->geometry_preview->scene.meshes.empty()) {
                operation_failure = source->data_failure.value_or(
                    diagnostics::Failure{"geometry_unavailable", "Physics shape has no drawable geometry"});
                return false;
            }
            if (!source->geometry_preview->validate(operation_failure)) {
                return false;
            }
            snapshot.source = source->geometry_preview;
        } else {
            operation_failure = diagnostics::Failure{"unsupported_preview_source",
                qcodex::localization::message(
                    "message.session-source.provider_has_no_source_reader_for_this_preview_contract")};
            return false;
        }
        return true;
    }
    std::span<const PreviewerDescriptor> media_previewers() {
        return descriptors;
    }

    bool MediaPreviewer::open(std::string_view id,
        MediaPreviewer &operation_output,
        diagnostics::Failure &operation_failure,
        Configuration configuration) {
        MediaPreviewer result;
        const auto found = std::ranges::find(descriptors, id, &PreviewerDescriptor::id);
        if (found == descriptors.end()) {
            operation_failure = diagnostics::Failure{
                "unknown_previewer", qcodex::localization::message("message.media-previewer.unknown_media_previewer")};
            return false;
        }
        result.kind = static_cast<Kind>(found - descriptors.begin());
        Configuration normalized;
        if (!result.validate_settings(configuration, normalized, operation_failure)) {
            return false;
        }
        result.configuration = std::move(normalized);
        operation_output = std::move(result);
        return true;
    }

    const PreviewerDescriptor &MediaPreviewer::descriptor() const {
        return descriptors[static_cast<std::size_t>(this->kind)];
    }

    SettingsSchema MediaPreviewer::settings_schema() const {
        SettingsSchema result;
        if (this->kind == Kind::model || this->kind == Kind::scene || this->kind == Kind::animation) {
            result.fields.push_back({"discover_references",
                qcodex::localization::message("message.media-previewer.discover_references"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                false});
            result.fields.push_back({"lod",
                "LOD",
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                255,
                0});
        }
        if (this->kind <= Kind::material) {
            result.fields.push_back({"mip",
                qcodex::localization::message("message.media-previewer.mip_blank_for_highest_local_quality"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                31,
                nullptr,
                true});
            result.fields.push_back({"decode_images",
                qcodex::localization::message("message.media-previewer.read_pixels"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                true});
            result.fields.push_back({"all_images",
                qcodex::localization::message("message.media-previewer.read_all_image_slots"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                false});
        }
        if (this->kind == Kind::image) {
            result.fields.push_back({"layer",
                qcodex::localization::message("message.media-previewer.image_layer_or_face"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                65535,
                nullptr,
                true,
                true});
            result.fields.push_back({"slice",
                qcodex::localization::message("message.media-previewer.image_depth_slice"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                65535,
                nullptr,
                true,
                true});
        }
        if (this->kind == Kind::scene) {
            result.fields.push_back({"mode",
                qcodex::localization::message("message.media-previewer.scene_mode"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
            result.fields.push_back({"environment_member",
                qcodex::localization::message("message.media-previewer.scene_environment_member"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
            result.fields.push_back({"variant_slot",
                qcodex::localization::message("message.media-previewer.original_variant_slot"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
            result.fields.push_back({"variant",
                qcodex::localization::message("message.media-previewer.original_variant"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
            result.fields.push_back({"variant_choices",
                qcodex::localization::message("message.media-previewer.original_variant_choices"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
        }
        if (this->kind == Kind::material) {
            result.fields.push_back({"entry",
                qcodex::localization::message("message.media-previewer.original_material_entry"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
        }
        if (this->kind == Kind::audio) {
            result.fields.push_back({"locale",
                qcodex::localization::message("message.media-previewer.audio_locale"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                nullptr,
                true,
                true});
            result.fields.push_back({"variation",
                qcodex::localization::message("message.media-previewer.audio_variation"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                UINT32_MAX,
                0,
                false,
                true});
        }
        return result;
    }

    bool MediaPreviewer::validate_settings(
        const Configuration &value, Configuration &operation_output, diagnostics::Failure &operation_failure) const {
        return normalize_settings(settings_schema(), value, operation_output, operation_failure);
    }

    bool MediaPreviewer::check_input(Kind kind, diagnostics::Failure &operation_failure, bool present) const {
        if (this->kind != kind || !present) {
            operation_failure = diagnostics::Failure{"invalid_preview_data",
                qcodex::localization::message(
                    "message.media-previewer.media_input_does_not_match_the_selected_previewer")};
            return false;
        }
        return true;
    }

    asset::ImageReadOptions MediaPreviewer::appearance_image_options(asset::ImageReadOptions options) const {
        const auto &values = this->configuration.values;
        const auto &mip = values.at("mip");
        options.mip = mip.is_null() ? std::nullopt : std::optional(mip.as<std::uint32_t>());
        options.metadata_only = !values.at("decode_images").get<bool>();
        return options;
    }

    bool MediaPreviewer::image_options(asset::ImageReadOptions &operation_output,
        diagnostics::Failure &operation_failure,
        asset::ImageReadOptions options) const {
        if (!check_input(Kind::image, operation_failure)) {
            return false;
        }

        options = appearance_image_options(std::move(options));
        const auto &layer = this->configuration.values.at("layer");
        const auto &slice = this->configuration.values.at("slice");
        if (!layer.is_null()) {
            options.layer = layer.as<std::uint32_t>();
        }
        if (!slice.is_null()) {
            options.slice = slice.as<std::uint32_t>();
            options.middle_slice = false;
        }
        operation_output = std::move(options);
        return true;
    }

    bool MediaPreviewer::model_options(asset::ModelReadOptions &operation_output,
        diagnostics::Failure &operation_failure,
        asset::ModelReadOptions options) const {
        if (!check_input(Kind::model, operation_failure)) {
            return false;
        }

        options.discover_references = this->configuration.values.at("discover_references").get<bool>();
        options.lod = this->configuration.values.at("lod").as<std::uint32_t>();
        options.images = this->configuration.values.at("decode_images").get<bool>();
        options.all_images = this->configuration.values.at("all_images").get<bool>();
        options.image_options = appearance_image_options(std::move(options.image_options));
        options.image_options.native_max_edge = options.image_options.max_edge && !options.image_options.mip
            ? std::optional(options.image_options.max_edge)
            : std::nullopt;
        operation_output = options;
        return true;
    }

    bool MediaPreviewer::scene_options(asset::SceneReadOptions &operation_output,
        diagnostics::Failure &operation_failure,
        asset::SceneReadOptions options) const {
        if (!check_input(Kind::scene, operation_failure)) {
            return false;
        }

        const auto &mode = this->configuration.values.at("mode");
        if (!mode.is_null()) {
            options.mode_ordinal = mode.as<std::uint32_t>();
        }
        const auto &environment = this->configuration.values.at("environment_member");
        if (!environment.is_null()) {
            options.environment_member = environment.as<std::uint32_t>();
        }
        const auto &slot = this->configuration.values.at("variant_slot");
        const auto &variant = this->configuration.values.at("variant");
        if (slot.is_null() != variant.is_null()) {
            operation_failure = {"invalid_preview", "Native variant requires both the slot and its variant ordinal"};
            return false;
        }
        if (!slot.is_null()) {
            options.variant_selections.push_back({slot.as<std::uint32_t>(), variant.as<std::uint32_t>()});
        }
        const auto &choices = this->configuration.values.at("variant_choices");
        if (!choices.is_null()) {
            for (const auto &choice : choices.get_array()) {
                if (!choice.is_array() || choice.get_array().size() != 2) {
                    operation_failure = {"invalid_preview", "An original variant choice needs a [slot, variant] pair"};
                    return false;
                }
                const auto &pair = choice.get_array();
                std::int64_t source_slot, source_variant;
                if (!serialization::read_integer_value(pair[0], source_slot) || source_slot < 0 ||
                    source_slot > UINT32_MAX || !serialization::read_integer_value(pair[1], source_variant) ||
                    source_variant < 0 || source_variant > UINT32_MAX) {
                    operation_failure = {
                        "invalid_preview", "Original variant choices require zero-based UInt32 ordinals"};
                    return false;
                }
                if (std::ranges::find(options.variant_selections, source_slot, &asset::SceneVariantSelection::slot) !=
                    options.variant_selections.end()) {
                    operation_failure = {
                        "invalid_preview", "An original slot has more than one explicit variant choice"};
                    return false;
                }
                options.variant_selections.push_back(
                    {static_cast<std::uint32_t>(source_slot), static_cast<std::uint32_t>(source_variant)});
            }
        }
        options.discover_references = this->configuration.values.at("discover_references").get<bool>();
        options.images = this->configuration.values.at("decode_images").get<bool>();
        options.all_images = this->configuration.values.at("all_images").get<bool>();
        options.image_options = appearance_image_options(std::move(options.image_options));
        options.image_options.native_max_edge = options.image_options.max_edge && !options.image_options.mip
            ? std::optional(options.image_options.max_edge)
            : std::nullopt;
        operation_output = options;
        return true;
    }

    bool MediaPreviewer::material_options(asset::MaterialReadOptions &operation_output,
        diagnostics::Failure &operation_failure,
        asset::MaterialReadOptions options) const {
        if (!check_input(Kind::material, operation_failure)) {
            return false;
        }

        options.images = this->configuration.values.at("decode_images").get<bool>();
        options.all_images = this->configuration.values.at("all_images").get<bool>();
        const auto &entry = this->configuration.values.at("entry");
        if (!entry.is_null()) {
            options.entry_ordinal = entry.as<std::uint32_t>();
        }
        options.image_options = appearance_image_options(std::move(options.image_options));
        operation_output = options;
        return true;
    }

    bool MediaPreviewer::animation_options(asset::AnimationReadOptions &operation_output,
        diagnostics::Failure &operation_failure,
        asset::AnimationReadOptions options) const {
        if (!check_input(Kind::animation, operation_failure)) {
            return false;
        }

        options.discover_references = this->configuration.values.at("discover_references").get<bool>();
        operation_output = options;
        return true;
    }
} // namespace qcodex::preview
