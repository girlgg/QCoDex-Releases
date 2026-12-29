#include <qcodex/localization/message.hpp>
#include "configuration.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace qcodex::preview {
    namespace {
        const auto descriptors = [] {
            std::array<PreviewerDescriptor, 9> result;
            constexpr std::array kinds = {
                "model", "scene", "image", "material", "animation", "audio", "shape", "surface_set", "particle"};
            const std::array names = {qcodex::localization::message("ui.AssemblyPane.model"),
                qcodex::localization::message("message.media-previewer.scene"),
                qcodex::localization::message("message.material-inspector.image"),
                qcodex::localization::message("message.catalog-controller.material"),
                qcodex::localization::message("ui.Main.animation"),
                qcodex::localization::message("ui.AudioPane.audio"),
                qcodex::localization::message("ui.AssetType.physics_fx_shape"),
                qcodex::localization::message("ui.AssetType.model_surface_set"),
                localization::message("ui.AssetPane.particles")};
            for (std::size_t i = 0; i < result.size(); ++i) {
                result[i] = {std::string("builtin.preview.") + kinds[i],
                    1,
                    names[i],
                    qcodex::localization::message(
                        "message.media-previewer.bounded_read_only_preview_game_providers_explicitly_register_input_capabilities"),
                    {std::string("qcodex.preview.input.") + kinds[i], 1},
                    {std::string("qcodex.preview.") + kinds[i], 1},
                    std::string("builtin.view.") +
                        (std::string_view(kinds[i]) == "surface_set"       ? "shape"
                                : std::string_view(kinds[i]) == "particle" ? "scene"
                                                                           : kinds[i])};
            }
            return result;
        }();

        /** @brief 读取可表示为有限 Float32 的 JSON 数值。 */
        bool motion_number(const glz::generic_sorted_u64 &value, float &output) {
            if (!value.is_number()) {
                return false;
            }
            const auto number = value.as<double>();
            if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) {
                return false;
            }
            output = static_cast<float>(number);
            return true;
        }

        /** @brief 按原始轴或履带顺序读取固定宽度的输入。 */
        bool motion_vector(const glz::generic_sorted_u64 &value, std::span<float> output) {
            if (!value.is_array() || value.get_array().size() != output.size()) {
                return false;
            }
            for (std::size_t i = 0; i < output.size(); ++i) {
                if (!motion_number(value.get_array()[i], output[i])) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 解析原查询距离、无命中和等待结果，保留每侧声明顺序。 */
        bool suspension_contacts(
            const glz::generic_sorted_u64 &value, std::array<std::vector<asset::VehicleSuspensionContact>, 2> &output) {
            if (!value.is_object() || value.get_object().size() != 2) {
                return false;
            }
            const auto &fields = value.get_object();
            constexpr std::array sides{"left", "right"};
            using State = asset::VehicleSuspensionContact::State;
            for (std::size_t side = 0; side < sides.size(); ++side) {
                const auto found = fields.find(sides[side]);
                if (found == fields.end() || !found->second.is_array() || found->second.get_array().empty()) {
                    return false;
                }
                for (const auto &sample : found->second.get_array()) {
                    if (sample.is_null()) {
                        output[side].push_back({State::miss});
                    } else if (sample.is_string() && sample.get_string() == "pending") {
                        output[side].push_back({State::pending});
                    } else {
                        float distance;
                        if (!motion_number(sample, distance) || sample.as<double>() < 0.0) {
                            return false;
                        }
                        output[side].push_back({State::hit, distance});
                    }
                }
            }
            return true;
        }

        /** @brief 读取源实体种子及左右侧别健康值。 */
        bool road_wheel_state(const glz::generic_sorted_u64 &value, asset::VehicleRoadWheelState &output) {
            if (!value.is_object() || value.get_object().size() != 2) {
                return false;
            }
            const auto &fields = value.get_object();
            const auto seed = fields.find("entity_seed");
            const auto health = fields.find("side_health");
            if (seed == fields.end() || !seed->second.is_number() || health == fields.end() ||
                !motion_vector(health->second, output.side_health)) {
                return false;
            }
            const auto bits = seed->second.as<double>();
            if (!std::isfinite(bits) || bits < 0 || bits > std::numeric_limits<std::uint32_t>::max() ||
                bits != std::trunc(bits)) {
                return false;
            }
            for (const auto &side : health->second.get_array()) {
                const auto ratio = side.as<double>();
                if (ratio < 0 || ratio > 1) {
                    return false;
                }
            }
            output.entity_seed = static_cast<std::uint32_t>(bits);
            return true;
        }

        /** @brief 读取单步重放时间、运动及可选的悬挂和负重轮输入。 */
        bool track_motion_step(const glz::generic_sorted_u64 &value, asset::VehicleTrackMotionStep &output) {
            if (!value.is_object()) {
                return false;
            }
            const auto &fields = value.get_object();
            const auto step = fields.find("step");
            const auto contacts = fields.find("suspension_contacts");
            const auto road = fields.find("road_wheel_state");
            const std::size_t declared = 2 + (contacts != fields.end()) + (road != fields.end());
            if (fields.size() != declared || step == fields.end() ||
                !motion_number(step->second, output.delta_seconds) || step->second.as<double>() < 0.0) {
                return false;
            }
            if (contacts != fields.end() &&
                !suspension_contacts(contacts->second, output.suspension_contacts.emplace())) {
                return false;
            }
            if (road != fields.end() && !road_wheel_state(road->second, output.road_wheel_state.emplace())) {
                return false;
            }
            if (const auto wheel = fields.find("wheel_rates"); wheel != fields.end()) {
                return motion_vector(wheel->second, output.motion.emplace<std::array<float, 2>>());
            }
            const auto body = fields.find("body_motion");
            if (body == fields.end() || !body->second.is_object() || body->second.get_object().size() != 3) {
                return false;
            }
            const auto &vectors = body->second.get_object();
            auto &sample = output.motion.emplace<asset::VehicleTrackBodyMotion>();
            const auto angular = vectors.find("angular_velocity");
            const auto linear = vectors.find("linear_velocity");
            const auto forward = vectors.find("forward");
            return angular != vectors.end() && linear != vectors.end() && forward != vectors.end() &&
                motion_vector(angular->second, sample.angular_velocity) &&
                motion_vector(linear->second, sample.linear_velocity) && motion_vector(forward->second, sample.forward);
        }
        bool is_ff25_source(const source::FormatIdentity &identity) {
            return identity.provider_id == "native" && identity.family_id == "fastfile" &&
                identity.format_version == "25";
        }
    } // namespace

    void image_display_policy(asset::ImageReadOptions &options, const source::FormatIdentity &identity) {
        options.middle_slice = true;
        options.layer = 0;
        options.triangle_filter = is_ff25_source(identity);
    }
    bool MediaPreviewer::read_source(const catalog::Service &catalog_service,
        const source::SourceContext &installation,
        const Request &request,
        Snapshot &snapshot,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ReadProgressSink &progress,
        const asset::SceneLodSelection &select_lods,
        const asset::SceneProjectionSelection &select_projection,
        const asset::SourceGeometryPreview *map_base,
        bool static_decals) const {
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
            options.image_options.prefer_independent_part = true;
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
        } else if (kind == Kind::scene || kind == Kind::particle) {
            asset::SceneReadOptions options;
            if (request.dependency_selections.size() > 1) {
                operation_failure = {"invalid_preview", "Scene preview accepts at most one visual environment"};
                return false;
            }
            if (!request.dependency_selections.empty()) {
                options.visual_environment = request.dependency_selections.front();
            }
            options.materials = true;
            options.inspect_materials = request.inspect_materials;
            options.image_options.max_edge = request.max_edge;
            // FF25 视口与检查器消费原生载荷。原生材质仍自行声明 CPU 数据表的精确读取。
            options.image_options.rgba = !is_ff25_source(ref.identity);
            options.image_options.tone_map = options.image_options.rgba;
            image_display_policy(options.image_options, ref.identity);
            options.image_options.native_mips = request.max_edge == 0;
            options.image_options.prefer_independent_part = true;
            options.shaders = true;

            options.stream_progress = stream_progress;
            options.read_progress = geometry_progress;
            asset::SceneReadOptions configured;
            if (kind == Kind::particle) {
                options.image_options = appearance_image_options(std::move(options.image_options));
                configured = std::move(options);
            } else {
                if (!scene_options(configured, operation_failure, std::move(options))) {
                    return false;
                }
                const auto &stream_geometry = configuration.values.at("stream_map_geometry");
                if (is_ff25_source(ref.identity) && ref.type_id == "native:25:02dbd7a1" &&
                    stream_geometry.is_boolean() && stream_geometry.get_boolean()) {
                    configured.select_model_lods = select_lods;
                    configured.select_projection = select_projection;
                    configured.map_base = map_base;
                    configured.static_decals = static_decals;
                    configured.map_overview = !select_lods;
                }
                const auto &map_mips = configuration.values.at("map_material_mips");
                if (is_ff25_source(ref.identity) && !configured.image_options.mip && map_mips.is_boolean() &&
                    map_mips.get_boolean()) {
                    constexpr std::uint32_t base_edge = 512;
                    configured.base_material_texture_edge =
                        std::min(configured.image_options.native_max_edge.value_or(base_edge), base_edge);
                }
                const auto &context = configuration.values.at("vehicle_context");
                if (!context.is_null()) {
                    catalog::CatalogEntry entry;
                    if (!catalog_service.asset(installation, context.get_string(), entry, operation_failure, stop)) {
                        return false;
                    }
                    configured.vehicle_context = std::move(entry.ref);
                }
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
            options.prefer_independent_part = true;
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
            const auto &program = configuration.values.at("program_source");
            if (!program.is_null()) {
                const auto &id = program.get_string();
                if (options.program_source && options.program_source->asset_id != id) {
                    operation_failure = {"invalid_preview", "Material preview received conflicting program sources"};
                    return false;
                }
                catalog::CatalogEntry entry;
                if (!catalog_service.asset(installation, id, entry, operation_failure, stop)) {
                    return false;
                }
                options.program_source = std::move(entry.ref);
            }
            options.shaders = true;
            options.preview_instance = true;
            options.image_options.max_edge = request.max_edge;
            options.image_options.rgba = true;
            options.image_options.tone_map = true;
            image_display_policy(options.image_options, ref.identity);
            options.image_options.native_mips = request.max_edge == 0;
            options.image_options.prefer_independent_part = true;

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
        if (this->kind <= Kind::material || this->kind == Kind::particle) {
            result.fields.push_back({"mip",
                qcodex::localization::message("message.media-previewer.mip_blank_for_highest_local_quality"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::integer,
                0,
                31,
                nullptr,
                true});
        }
        if (this->kind <= Kind::material) {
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
            result.fields.push_back({"map_material_mips",
                qcodex::localization::message("message.media-previewer.map_material_mips"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                nullptr,
                true});
            result.fields.push_back({"stream_map_geometry",
                qcodex::localization::message("message.media-previewer.stream_map_geometry"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                nullptr,
                true});
            result.fields.push_back({"coarse_static_lods",
                qcodex::localization::message("message.media-previewer.coarse_static_lods"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::boolean,
                0,
                0,
                false});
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
            result.fields.push_back({"vehicle_context",
                qcodex::localization::message("message.media-previewer.original_vehicle_context_asset"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::string,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"vehicle_track_phases",
                qcodex::localization::message("message.media-previewer.vehicle_track_phases"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"vehicle_track_motion",
                qcodex::localization::message("message.media-previewer.vehicle_track_motion"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"character_patch_bundles",
                qcodex::localization::message("message.media-previewer.character_patch_bundles"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"character_eye_channels",
                qcodex::localization::message("message.media-previewer.character_eye_channels"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"character_eye_target",
                qcodex::localization::message("message.media-previewer.character_eye_target"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"character_surface_scalars",
                qcodex::localization::message("message.media-previewer.character_surface_scalars"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"terrain_focus_xz",
                qcodex::localization::message("message.media-previewer.terrain_focus_xz"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::array,
                0,
                0,
                nullptr,
                true,
                true});
            result.fields.push_back({"shadow_sampling",
                qcodex::localization::message("message.media-previewer.shadow_sampling"),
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
            result.fields.push_back({"program_source",
                qcodex::localization::message("message.media-previewer.original_material_program_asset"),
                qcodex::localization::message("message.media-previewer.read"),
                ParameterType::string,
                0,
                0,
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
        options.metadata_only = kind != Kind::particle && !values.at("decode_images").get<bool>();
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

        options.coarse_static_lods = this->configuration.values.at("coarse_static_lods").get<bool>();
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
        const auto &phases = this->configuration.values.at("vehicle_track_phases");
        if (!phases.is_null()) {
            const auto &values = phases.get_array();
            std::array<float, 2> parsed;
            if (values.size() != parsed.size()) {
                operation_failure = {"invalid_preview", "Track phases require [left phase, right phase]"};
                return false;
            }
            for (std::size_t i = 0; i < parsed.size(); ++i) {
                const auto value = values[i].is_number() ? values[i].as<double>() : -1.0;
                if (!std::isfinite(value) || value < 0.0 || value >= 1.0) {
                    operation_failure = {"invalid_preview", "Track phases must be in the interval [0, 1)"};
                    return false;
                }
                parsed[i] = static_cast<float>(value);
                if (parsed[i] == 1.0f) {
                    parsed[i] = 0.0f;
                }
            }
            options.vehicle_track_phases = parsed;
        }
        const auto &motion = this->configuration.values.at("vehicle_track_motion");
        if (!motion.is_null()) {
            if (options.vehicle_track_phases || motion.get_array().empty()) {
                operation_failure = {
                    "invalid_preview", "Track motion needs one or more steps and cannot use explicit phases"};
                return false;
            }
            for (const auto &value : motion.get_array()) {
                asset::VehicleTrackMotionStep step;
                if (!track_motion_step(value, step)) {
                    operation_failure = {"invalid_preview",
                        "Track motion needs nonnegative seconds, motion inputs, and valid optional suspension contacts and road wheel state"};
                    return false;
                }
                options.vehicle_track_motion.push_back(std::move(step));
            }
        }
        const auto &sampling = this->configuration.values.at("shadow_sampling");
        if (!sampling.is_null()) {
            std::array<float, 7> inputs{};
            if (!sampling.is_array() || sampling.get_array().size() != inputs.size()) {
                operation_failure = {"invalid_preview", "Outdoor shadow sampling requires seven parameters"};
                return false;
            }
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                const auto &item = sampling.get_array()[i];
                const auto value = item.is_number() ? item.as<double>() : -1.0;
                if (!std::isfinite(value) || value < 0 || value > std::numeric_limits<float>::max() ||
                    (i < 2 && (value < 1 || value > 36 || value != std::floor(value))) ||
                    (i == 4 && (value < 1 || value >= 180)) || (i == 6 && (value > 63 || value != std::floor(value)))) {
                    operation_failure = {
                        "invalid_preview", "Invalid outdoor shadow sampling value at index " + std::to_string(i)};
                    return false;
                }
                inputs[i] = static_cast<float>(value);
            }
            options.shadow_sampling = inputs;
        }
        const auto &focus = this->configuration.values.at("terrain_focus_xz");
        if (!focus.is_null()) {
            if (!focus.is_array() || focus.get_array().size() != 2) {
                operation_failure = {"invalid_preview", "Terrain focus requires world X and Z"};
                return false;
            }
            std::array<float, 2> coordinates{};
            for (std::size_t axis = 0; axis < coordinates.size(); ++axis) {
                const auto &coordinate = focus.get_array()[axis];
                if (!coordinate.is_number() || !std::isfinite(coordinate.as<double>()) ||
                    std::abs(coordinate.as<double>()) > std::numeric_limits<float>::max()) {
                    operation_failure = {"invalid_preview", "Terrain focus requires finite float32 coordinates"};
                    return false;
                }
                coordinates[axis] = static_cast<float>(coordinate.as<double>());
            }
            options.terrain_focus_xz = coordinates;
        }
        const auto &character_scalars = this->configuration.values.at("character_surface_scalars");
        if (!character_scalars.is_null()) {
            for (const auto &entry : character_scalars.get_array()) {
                if (!entry.is_array() || entry.get_array().size() != 2 || !entry.get_array()[0].is_string() ||
                    !entry.get_array()[1].is_number()) {
                    operation_failure = {"invalid_preview",
                        "Each character surface scalar entry requires a field identity and a scalar"};
                    return false;
                }
                const auto value = entry.get_array()[1].as<double>();
                if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max()) {
                    operation_failure = {
                        "invalid_preview", "Character surface scalar values must be finite float32 scalars"};
                    return false;
                }
                options.character_surface_scalars.emplace_back(
                    entry.get_array()[0].get_string(), static_cast<float>(value));
            }
        }
        const auto &eyes = this->configuration.values.at("character_eye_channels");
        if (!eyes.is_null()) {
            const auto &values = eyes.get_array();
            std::array<float, 4> parsed;
            if (values.size() != parsed.size()) {
                operation_failure = {"invalid_preview", "Eye channels require two values per eye, left then right"};
                return false;
            }
            for (std::size_t i = 0; i < parsed.size(); ++i) {
                const auto value = values[i].is_number() ? values[i].as<double>() : 2.0;
                if (!std::isfinite(value) || value < -1.0 || value > 1.0) {
                    operation_failure = {"invalid_preview", "Each eye channel must be finite and in [-1, 1]"};
                    return false;
                }
                parsed[i] = static_cast<float>(value);
            }
            options.character_eye_channels = parsed;
        }
        const auto &target = this->configuration.values.at("character_eye_target");
        if (!target.is_null()) {
            std::array<float, 14> inputs{};
            if (!eyes.is_null() || !target.is_array() || target.get_array().size() != inputs.size()) {
                operation_failure = {
                    "invalid_preview", "Eye target requires 14 inputs and excludes direct eye channels"};
                return false;
            }
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                const auto &item = target.get_array()[i];
                if (!item.is_number() || !std::isfinite(item.as<double>()) ||
                    std::abs(item.as<double>()) > std::numeric_limits<float>::max()) {
                    operation_failure = {"invalid_preview", "Eye target inputs must be finite float32 scalars"};
                    return false;
                }
                inputs[i] = static_cast<float>(item.as<double>());
            }
            options.character_eye_target = inputs;
        }
        const auto &patches = this->configuration.values.at("character_patch_bundles");
        if (!patches.is_null()) {
            for (const auto &patch : patches.get_array()) {
                if (!patch.is_string() || patch.get_string().empty()) {
                    operation_failure = {"invalid_preview", "A Frostbite patch choice must be an original bundle URI"};
                    return false;
                }
                options.character_patch_bundles.push_back(patch.get_string());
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
