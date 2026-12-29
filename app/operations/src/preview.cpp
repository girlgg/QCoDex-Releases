#include <qcodex/serialization/json.hpp>
#include <qcodex/application/preview.hpp>
#include <qcodex/application/material_services.hpp>
#include <qcodex/preview/capture_settings.hpp>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/io/read_only_file.hpp>
namespace qcodex::application::selection_storage {
    struct Identity {
        std::string provider, game, build;
    };
    /// @brief 预览选择文件的已知信封；source 原始片段交给 Sequences 的来源结构解析。
    struct Document {
        std::string schema, resource_id;
        Identity identity;
        glz::raw_json source;
    };
}
namespace qcodex::application::configuration_storage {
    struct Document {
        std::uint32_t schema_version = 0;
        glz::generic_sorted_u64 values;
    };
}
template<> struct glz::meta<qcodex::application::configuration_storage::Document> {
    using T = qcodex::application::configuration_storage::Document;
    static constexpr auto value = glz::object(
        "schema_version", qcodex::serialization::IntegerField<&T::schema_version>::value, "values", &T::values);
};
namespace qcodex::application {
    std::shared_ptr<const pipeline::Pipeline> MaterialServices::select(pipeline::Kind kind) const {
        switch (kind) {
        case pipeline::Kind::bf:
            return bf;
        case pipeline::Kind::ff:
            return ff;
        case pipeline::Kind::qcodex:
            return workbench;
        }
        return {};
    }

    std::shared_ptr<const pipeline::Pipeline> MaterialServices::select(
        const preview::Snapshot &snapshot, bool primitive) const {
        if (preview::accepts_geometry(snapshot, *bf)) {
            return bf;
        }
        if (!primitive && preview::accepts_geometry(snapshot, *ff)) {
            return ff;
        }
        return workbench;
    }

    std::shared_ptr<const pipeline::Pipeline> MaterialServices::select(
        const preview::Snapshot &snapshot, preview::CaptureSettings &settings) const {
        if (!settings.automatic_pipeline) {
            return select(settings.pipeline_kind);
        }
        auto selected = select(snapshot);
        settings.pipeline_kind = selected->kind();
        settings.automatic_pipeline = false;
        if (!settings.explicit_screen_occlusion) {
            settings.screen_occlusion = settings.pipeline_kind == pipeline::Kind::ff;
        }
        return selected;
    }

    bool open_preview(const preview::Service &service,
        const source::SourceContext &installation,
        preview::Request request,
        preview::Session &operation_output,
        diagnostics::Failure &operation_failure,
        preview::Session *previous,
        bool settled) {
        const auto snapshot = previous && settled ? previous->snapshot() : nullptr;
        const auto *old = snapshot ? std::get_if<preview::AssetOrigin>(&snapshot->request.origin) : nullptr;
        const auto *current = std::get_if<preview::AssetOrigin>(&request.origin);
        if (old && current && *old == *current && snapshot->request.previewer_id == request.previewer_id &&
            snapshot->request.original_asset == request.original_asset &&
            snapshot->request.inspect_materials == request.inspect_materials &&
            snapshot->request.dependency_selections == request.dependency_selections &&
            snapshot->request.window_bytes == request.window_bytes && snapshot->request.max_edge == request.max_edge) {
            auto session = *previous;
            if (!session.update(request.configuration, operation_failure)) {
                return false;
            }

            *previous = {};
            operation_output = std::move(session);
            return true;
        }
        qcodex::preview::Session session;
        if (!service.open(installation, std::move(request), session, operation_failure)) {
            return false;
        }
        if (previous) {
            previous->close();
        }
        operation_output = std::move(session);
        return true;
    }
    /** @brief 同步与异步组装共用同一套配置、读取和来源冻结规则。 */
    static bool read_composition(const composition::ICharacters &characters, const composition::IWeapons &weapons,
        std::string_view registration, const source::SourceContext &installation, const composition::ModelSource &selection,
        preview::Request &request, std::shared_ptr<const composition::ModelDocument> &source, diagnostics::Failure &operation_failure,
        std::stop_token stop, bool initial_cache_only, const composition::RosterProgressSink &progress,
        const asset::StreamProgressSink &stream_progress, const asset::GeometryReadProgressSink &geometry_progress) {
        request.previewer_id = "builtin.preview.model";
        if (const auto *character = std::get_if<composition::CharacterSelection>(&selection)) {
            request.configuration.values["lod"] = character->lod;
        }
        qcodex::preview::MediaPreviewer original;
        if (!preview::MediaPreviewer::open(request.previewer_id, original, operation_failure, request.configuration)) {
            return false;
        }
        request.configuration = original.read_configuration();
        auto read_configuration = request.configuration;
        if (initial_cache_only) {
            const auto &values = read_configuration.values;
            const auto mip = values.contains("mip") ? values.at("mip") : glz::generic_sorted_u64{};
            if (values.contains("decode_images") && !values.at("decode_images").is_boolean()) {
                operation_failure = {"invalid_preview", "Invalid JSON field: decode_images"};
                return false;
            }
            const bool decode = !values.contains("decode_images") || values.at("decode_images").get_boolean();
            if (decode && (mip.is_null() || serialization::equal_values(mip, glz::generic_sorted_u64(0)))) {
                read_configuration.values["mip"] = nullptr;
            }
        }
        qcodex::preview::MediaPreviewer factory;
        if (!preview::MediaPreviewer::open(request.previewer_id, factory, operation_failure, read_configuration)) {
            return false;
        }
        asset::ModelReadOptions options;
        options.materials = options.shaders = true;
        options.stream_progress = stream_progress;
        options.read_progress = geometry_progress;
        options.inspect_materials = request.inspect_materials;
        options.dependency_selections = request.dependency_selections;

        options.image_options.max_edge = request.max_edge;
        options.image_options.rgba = options.image_options.tone_map = true;
        preview::image_display_policy(options.image_options, installation.identity);
        options.image_options.native_mips = request.max_edge == 0;
        options.image_options.prefer_independent_part = true;
        asset::ModelReadOptions configured;
        if (!factory.model_options(configured, operation_failure, std::move(options))) {
            return false;
        }
        composition::ModelDocument document;
        if (!std::visit([&](const auto &selected) -> bool {
            using T = std::decay_t<decltype(selected)>;
            if constexpr (std::is_same_v<T, composition::CharacterSelection>) {
                QCODEX_MEASURE_SCOPE(Composition::ReadCharacter);
                qcodex::composition::ModelDocument validation_value;
                if (!characters.geometry_preview(
                        installation, selected, configured, validation_value, operation_failure, stop, progress)) {
                    return false;
                }
                document = std::move(validation_value);
                return true;

            } else if constexpr (std::is_same_v<T, composition::WeaponSelection>) {
                qcodex::composition::ModelDocument validation_value;
                if (!weapons.geometry_preview(
                        installation, selected, configured, validation_value, operation_failure, stop, progress)) {
                    return false;
                }
                document = std::move(validation_value);
                return true;

            } else if constexpr (std::is_same_v<T, composition::WeaponConfiguration>) {
                qcodex::composition::ModelDocument validation_value;
                if (!weapons.geometry_preview_configuration(
                        installation, selected, configured, validation_value, operation_failure, stop, progress)) {
                    return false;
                }
                document = std::move(validation_value);
                return true;

            } else {
                operation_failure = diagnostics::Failure{
                    "invalid_preview_selection", "Native model assets use an asset preview request"};
                return false;
            }
        }, selection)) {
            return false;
        }
        source = std::make_shared<const composition::ModelDocument>(std::move(document));
        request.origin = preview::composition_origin(std::string(registration), *source);

        return true;
    }

    bool start_composition_preview(const preview::Service &previews, const composition::ICharacters &characters,
        const composition::IWeapons &weapons, std::string registration, const source::SourceContext &installation,
        composition::ModelSource selection, preview::Session &output, diagnostics::Failure &failure) {
        preview::Request request;
        request.origin = preview::CompositionOrigin{installation.identity, std::move(registration), {}, std::move(selection)};
        request.previewer_id = "builtin.preview.model";
        request.inspect_materials = true;
        request.configuration.values["decode_images"] = true;
        return previews.start_assembly(installation, std::move(request),
            [&characters, &weapons](const source::SourceContext &context, preview::Request &current,
                std::shared_ptr<const composition::ModelDocument> &model, diagnostics::Failure &issue,
                std::stop_token stop, const preview::ReadProgressSink &report) {
            const auto origin = std::get<preview::CompositionOrigin>(current.origin);
            report(preview::AssemblyProgress{"assembly.relations",localization::message("ui.AssemblyPane.reading_relationships")});
            return read_composition(characters, weapons, origin.registration, context, origin.selection, current, model, issue,
                stop, true, [&](const composition::RosterProgress &value) {
                    report(preview::AssemblyProgress{value.phase,value.message,value.completed,value.total});
                }, report, report);
        }, output, failure);
    }
    bool open_composition(const preview::Service &previews,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        std::string_view registration,
        const source::SourceContext &installation,
        const composition::ModelSource &selection,
        preview::Request request,
        preview::Session &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool initial_cache_only,
        const composition::RosterProgressSink &progress,
        const asset::StreamProgressSink &stream_progress) {
        std::shared_ptr<const composition::ModelDocument> source;
        if (!read_composition(characters, weapons, registration, installation, selection, request, source, operation_failure,
            stop, initial_cache_only, progress, stream_progress, {})) {
            return false;
        }
        qcodex::preview::Session prepared_session;
        if (!previews.adopt(
                installation, std::move(request), std::move(source), prepared_session, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(prepared_session);
        return true;
    }
    namespace {
        bool load_json_text(const std::filesystem::path &path,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            const auto size = file.opened_observation().size;
            if (size > 4 * 1024 * 1024) {
                operation_failure = diagnostics::Failure{"resource_limit", "Preview configuration exceeds 4 MiB"};
                return false;
            }
            std::vector<std::byte> bytes;
            if (!file.read_bytes(0, std::size_t(size), bytes, operation_failure, stop)) {
                return false;
            }
            if (!file.verify(operation_failure)) {
                return false;
            }

            operation_output.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            return true;
        }
    } // namespace
    bool read_preview_selection(const std::filesystem::path &path,
        PreviewSelection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string text;
        if (!load_json_text(path, text, operation_failure, stop)) {
            return false;
        }
        selection_storage::Document document;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, text)) {
            operation_failure = {"invalid_preview_selection", glz::format_error(error, text)};
            return false;
        }
        if (document.schema != "qcodex.preview-selection/1") {
            operation_failure = {"invalid_preview_selection", "Unknown composition selection version"};
            return false;
        }
        composition::ModelSource source;
        if (!sequence::parse_source(document.source.str, source, operation_failure)) {
            return false;
        }
        operation_output = PreviewSelection{std::move(document.resource_id),
            {std::move(document.identity.provider),
                std::move(document.identity.game),
                std::move(document.identity.build)},
            std::move(source)};
        return true;
    }
    bool read_preview_configuration(const std::filesystem::path &path,
        preview::Configuration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string text;
        if (!load_json_text(path, text, operation_failure, stop)) {
            return false;
        }
        configuration_storage::Document document;
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(document, text)) {
            operation_failure = {"invalid_preview_settings", glz::format_error(error, text)};
            return false;
        }
        operation_output = preview::Configuration{document.schema_version, std::move(document.values)};
        return true;
    }
} // namespace qcodex::application
