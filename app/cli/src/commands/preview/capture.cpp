#include <qcodex/localization/message.hpp>
#include "commands/preview/capture.hpp"
#include <qcodex/preview/capture.hpp>
#include <qcodex/application/render.hpp>
#include <qcodex/application/sequences.hpp>
#include <qcodex/preview/document.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <ostream>

namespace qcodex::cli {
    int capture_preview_command(std::ostream &errors,
        std::ostream &output,
        Services &runtime,
        const application::MaterialServices &materials,
        const cli::CommandLine &args,
        std::stop_token stop) {
        std::unique_ptr<io::ReadOnlyFile> file;
        std::string settings = "{}";
        if (!args.preview().capture_settings.empty()) {
            io::ReadOnlyFile read_1_input_value;
            if (diagnostics::Failure read_1_input_failure;
                !io::ReadOnlyFile::open(args.preview().capture_settings, read_1_input_value, read_1_input_failure)) {
                return report_failure(errors, read_1_input_failure);
            }
            auto read_1 = std::move(read_1_input_value);
            file = std::make_unique<io::ReadOnlyFile>(std::move(read_1));
            const auto size = file->opened_observation().size;
            if (size > 4 * 1024 * 1024) {
                return report_failure(errors,
                    diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.audit.capture_settings_exceed_4_mib")});
            }
            std::vector<std::byte> bytes_input_value;
            if (diagnostics::Failure bytes_input_failure;
                !file->read_bytes(0, std::size_t(size), bytes_input_value, bytes_input_failure, stop)) {
                return report_failure(errors, bytes_input_failure);
            }
            auto bytes = std::move(bytes_input_value);
            settings.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            if (diagnostics::Failure checked_failure; !file->verify(checked_failure)) {
                return report_failure(errors, checked_failure);
            }
        }
        preview::CaptureSettings options;
        if (diagnostics::Failure settings_failure; !preview::read_capture_settings(
                settings, options, settings_failure, runtime.settings.initial().rendering)) {
            return report_failure(errors, settings_failure);
        }
        if (!args.location.empty() || !args.resource_id.empty()) {
            options.map_installation.emplace();
            diagnostics::Failure failure;
            if (!runtime.resolve_installation(
                    args.location, args.resource_id, *options.map_installation, failure, stop, args.text_encoding)) {
                return report_failure(errors, failure);
            }
        }
        if (options.highest_visible_mips && !options.map_installation) {
            return report_failure(
                errors, diagnostics::Failure{"invalid_capture_settings", "Highest visible mips require a map source"});
        }
        std::shared_ptr<const asset::SourceAnimation> clip;
        if (!args.preview().animation_document.empty()) {
            if (!args.preview().material.empty()) {
                return report_failure(errors,
                    diagnostics::Failure{
                        "invalid_render_input", "An explicit animation document requires a model document"});
            }
            qcodex::preview::Document document_input_value;
            if (diagnostics::Failure document_input_failure; !preview::read_document(
                    args.preview().animation_document, document_input_value, document_input_failure, stop)) {
                return report_failure(errors, document_input_failure);
            }
            auto document = std::move(document_input_value);
            const auto *animation =
                std::get_if<std::shared_ptr<const asset::SourceAnimation>>(&document.snapshot->source);
            if (!animation || !*animation) {
                return report_failure(errors,
                    diagnostics::Failure{
                        "invalid_render_input", "Animation document does not contain a native animation source"});
            }
            clip = *animation;
        }
        if (args.preview().operation == PreviewOperation::render) {
            application::RenderRequest request;
            request.settings = std::move(options);
            request.output = args.output;
            request.first_frame = args.preview().first_frame;
            request.last_frame = args.preview().last_frame;
            request.frames_per_second = args.preview().frame_rate;
            request.time_seconds = args.preview().time_seconds;
            request.filename = args.preview().render_filename;
            request.files.existing = args.preview().render_existing;
            request.maximum_inflight_bytes = args.preview().maximum_render_bytes;
            request.validation = args.preview().validation;
            if (!args.preview().material.empty()) {
                material::InstanceDesc material;
                material.algorithm = args.preview().material;
                material.program = args.preview().material_program.value_or("");
                material.label = material.algorithm;
                request.source = application::AuthoredRenderSource{std::move(material), args.preview().primitive_shape};
            } else {
                qcodex::preview::Document document_input_value;
                if (diagnostics::Failure document_input_failure; !preview::read_document(
                        args.preview().document, document_input_value, document_input_failure, stop)) {
                    return report_failure(errors, document_input_failure);
                }
                auto document = std::move(document_input_value);
                request.source = document.snapshot;
                if (const auto *editor = std::get_if<preview::EditorOrigin>(&document.snapshot->request.origin)) {
                    qcodex::application::PreparedSequence prepared_input_value;
                    if (diagnostics::Failure prepared_input_failure;
                        !application::prepare_sequence(runtime.resource_library,
                            runtime.catalog,
                            runtime.previews,
                            runtime.characters,
                            runtime.weapons,
                            {editor->snapshot, editor->project_id, editor->revision},
                            nullptr,
                            prepared_input_value,
                            prepared_input_failure,
                            stop)) {
                        return report_failure(errors, prepared_input_failure);
                    }
                    auto prepared = std::move(prepared_input_value);
                    request.source = prepared.snapshot;
                    request.playback = prepared.playback;
                }
            }
            if (const auto *snapshot = std::get_if<std::shared_ptr<const preview::Snapshot>>(&request.source)) {
                request.backend = materials.select(**snapshot, request.settings);
            } else {
                request.settings.automatic_pipeline = false;
                request.backend = materials.select(request.settings.pipeline_kind);
            }
            if (clip && request.playback) {
                return report_failure(errors,
                    diagnostics::Failure{
                        "invalid_render_input", "An explicit animation document requires a model document"});
            }
            request.animation = clip;
            request.animation_mode = args.preview().render_animation_mode;
            if (diagnostics::Failure validation; !application::validate_render_request(request, validation)) {
                return report_failure(errors, validation);
            }
            if (file) {
                if (diagnostics::Failure checked_failure; !file->verify(checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
            }
            application::OfflineRendering rendering(runtime.jobs, runtime.exports, runtime.catalog, materials.shaders);
            auto task = rendering.start_async(std::move(request));
            std::stop_callback cancel(stop, [task] {
                task.cancel();
            });
            auto completed = task.get();
            if (!completed.has_value()) {
                return report_failure(errors, completed.error());
            }
            const auto &result = completed.value();
            std::string json_input_value;
            if (diagnostics::Failure json_input_failure;
                !application::render_report_json(result, json_input_value, json_input_failure)) {
                return report_failure(errors, json_input_failure);
            }
            auto json = std::move(json_input_value);
            output << json << '\n';
            if (!output.good()) {
                return report_failure(errors, diagnostics::Failure{"io_error", "Could not write render result"});
            }
            return result.cancelled ? 130 : result.failure ? 1 : 0;
        }
        const preview::FramePublisher publisher = [&](render::RenderedFrame frame,
                                                      const std::function<bool(diagnostics::Failure &)> &verify,
                                                      preview::FramePublication &publication,
                                                      diagnostics::Failure &publication_failure,
                                                      std::stop_token token) {
            return application::publish_capture_frame(
                runtime.exports, args.output, std::move(frame), verify, publication, publication_failure, token);
        };
        preview::CaptureResult result;
        diagnostics::Failure failure;
        if (!args.preview().material.empty()) {
            material::InstanceDesc material;
            material.algorithm = args.preview().material;
            material.program = args.preview().material_program.value_or("");
            material.label = material.algorithm;
            options.automatic_pipeline = false;
            const auto &backend = *materials.select(options.pipeline_kind);
            if (!preview::capture_material(material,
                    args.preview().primitive_shape,
                    args.output,
                    publisher,
                    options,
                    backend,
                    materials.shaders,
                    runtime.jobs,
                    args.preview().validation,
                    result,
                    failure,
                    stop)) {
                return report_failure(errors, failure);
            }
        } else {
            preview::Document document;
            if (!preview::read_document(args.preview().document, document, failure, stop)) {
                return report_failure(errors, failure);
            }
            const auto &backend = *materials.select(*document.snapshot, options);
            if (!preview::capture_preview(std::move(document.snapshot),
                    args.output,
                    publisher,
                    options,
                    runtime.catalog,
                    backend,
                    materials.shaders,
                    runtime.jobs,
                    args.preview().validation,
                    result,
                    failure,
                    stop,
                    {},
                    {},
                    std::move(clip),
                    {},
                    {args.preview().time_seconds, args.preview().frame_rate, args.preview().render_animation_mode})) {
                return report_failure(errors, failure);
            }
        }
        if (file) {
            if (diagnostics::Failure checked_failure; !file->verify(checked_failure)) {
                return report_failure(errors, checked_failure);
            }
        }
        output << result.json << '\n';
        if (!output.good()) {
            return report_failure(errors, diagnostics::Failure{"io_error", "Could not write capture output"});
        }
        return result.success ? 0 : 1;
    }
} // namespace qcodex::cli
