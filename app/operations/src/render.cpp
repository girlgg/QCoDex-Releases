#include <qcodex/application/render.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <cmath>
#include <qcodex/serialization/json.hpp>
#include <format>
#include <chrono>
namespace qcodex::application::render_documents {
    /// @brief 已完成帧的真实测量；未知 GPU 耗时和跳过帧的编码耗时保持显式 null。
    struct Timings {
        std::uint64_t pose_ns = 0, record_ns = 0, submit_ns = 0, wait_ns = 0, readback_ns = 0;
        std::optional<std::uint64_t> gpu_render_ns, gpu_upload_ns, gpu_readback_ns, png_encode_ns, publish_ns;
    };
    struct Denoising {
        std::string requested, actual, state;
        std::uint32_t samples = 0;
        std::uint64_t enqueue_ns = 0;
        std::optional<std::uint64_t> filter_ns, sampling_ns, interop_ns, display_ns;
    };
    struct Frame {
        std::int64_t frame = 0;
        double time_seconds = 0;
        std::string path;
        bool skipped = false;
        std::uint32_t samples = 0;
        bool gpu_completed = true;
        Timings timings;
        Denoising denoising;
    };
    struct Failure {
        std::string code, message;
    };
    /// @brief 离线渲染报告的固定记录，来源和设置由各自所属方生成完整 JSON。
    struct Report {
        std::string schema = "qcodex.render-result/1";
        glz::raw_json scene, settings;
        std::string actual_pipeline, actual_renderer, lighting_source, recorded_display, model_format, installation_candidate;
        std::optional<std::uint32_t> effective_changelist;
        std::string exporter;
        std::uint64_t total = 0, preparation_ns = 0, published = 0, skipped = 0;
        bool cancelled = false;
        std::vector<Frame> frames;
        std::string status;
        std::optional<Failure> failure;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
template<> struct glz::meta<qcodex::application::render_documents::Report> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "failure" && !value;
        }
        return false;
    }
};
namespace qcodex::application {
    bool publish_capture_frame(const exporting::Service &exports,
        const std::filesystem::path &path,
        render::RenderedFrame frame,
        const std::function<bool(diagnostics::Failure &)> &verify,
        preview::FramePublication &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (path.extension() != L".png") {
            operation_failure =
                diagnostics::Failure{"invalid_render_output", "Rendered PNG output must use the .png extension"};
            return false;
        }
        std::unique_ptr<qcodex::exporting::Exporter> factory;
        if (!exports.create("builtin.rendered.png", factory, operation_failure)) {
            return false;
        }
        qcodex::exporting::Options options;
        if (!factory->parse(exporting::SettingsValue::object_t{}, options, operation_failure)) {
            return false;
        }
        exporting::ExecuteRequest request;
        request.output = path.parent_path().empty() ? std::filesystem::path(L".") : path.parent_path();
        request.staging = request.output;
        std::string stem;
        if (!io::encode_path(path.stem(), stem, operation_failure)) {
            return false;
        }
        request.stem = std::move(stem);
        request.options = std::move(options);
        request.settings.existing = exporting::ExistingFiles::error;
        qcodex::exporting::Exported output;
        if (!factory->execute(
                exporting::FrameData{std::make_shared<const render::RenderedFrame>(std::move(frame)), verify},
                request,
                output,
                operation_failure,
                stop)) {
            return false;
        }
        const auto *details = std::any_cast<exporting::RenderedImageDetails>(&output.details);
        if (!details) {
            operation_failure = {"invalid_export", "The rendered image exporter did not return publication details"};
            return false;
        }
        operation_output = preview::FramePublication{
            details->bytes, details->png_encode_ns.value_or(0), details->publish_ns.value_or(0)};
        return true;
    }
    std::string render_frame_stem(std::string pattern, std::int64_t frame) {
        const auto number = std::format("{:06}", frame);
        std::size_t at = 0;
        while ((at = pattern.find("{frame}", at)) != std::string::npos) {
            pattern.replace(at, 7, number);
            at += number.size();
        }
        return pattern;
    }
    bool validate_render_request(const RenderRequest &request, diagnostics::Failure &failure) {
        if (request.output.empty() || request.first_frame < 0 || request.last_frame < request.first_frame ||
            request.last_frame - request.first_frame > 1000000 || !std::isfinite(request.frames_per_second) ||
            request.frames_per_second <= 0 || request.frames_per_second > 100000 ||
            !std::isfinite(request.time_seconds) || request.time_seconds < 0 || request.maximum_inflight_bytes < 1024 ||
            request.filename.empty() || request.filename.find_first_of("/\\:") != std::string::npos) {
            failure = {"invalid_render_request",
                "Rendering requires an output directory, safe filename, finite time/rate and an ordered nonnegative frame range"};
            return false;
        }
        if (request.last_frame > request.first_frame && request.filename.find("{frame}") == std::string::npos) {
            failure = {"invalid_render_request", "A sequence filename must contain {frame}"};
            return false;
        }
        return preview::validate_capture_settings(request.settings, failure);
    }
    namespace {
        struct Execution {
            RenderRequest request;
            std::function<void(const NotificationProgress &)> progress;
            void report_progress(jobs::TaskContext context, jobs::Progress value) {
                context.report(value);
                if (progress) {
                    progress({value.stage_id,
                        value.detail,
                        value.unit,
                        value.completed,
                        value.total,
                        value.stage,
                        value.stages});
                }
            }
            RenderReport report;
            std::unique_ptr<preview::OfflineRenderer> renderer;
            preview::RenderInput input;
            std::shared_ptr<exporting::Exporter> factory;
            exporting::Options options;
            std::int64_t next = 0;
            bool frame_started = false;
            std::uint32_t samples = 0;
            RenderReport finish(std::optional<diagnostics::Failure> error = {}) {
                if (renderer) {
                    renderer->save_pipeline_cache();
                }
                renderer.reset();
                if (error) {
                    report.cancelled = error->kind == diagnostics::FailureKind::cancelled;
                    report.failure = *error;
                }
                return std::move(report);
            }
        };
        bool initialize(Execution &state,
            const exporting::Service &exports,
            const catalog::Service &catalog,
            std::shared_ptr<shader::CompilerCache> compilation,
            jobs::Executor &executor,
            jobs::TaskContext context,
            diagnostics::Failure &operation_failure) {
            if (!state.request.backend || state.request.backend->kind() != state.request.settings.pipeline_kind) {
                operation_failure = {"render_pipeline_mismatch", "Selected pipeline is missing or incompatible"};
                return false;
            }
            const auto &backend = *state.request.backend;
            const auto preparing = std::chrono::steady_clock::now();
            if (!validate_render_request(state.request, operation_failure)) {
                return false;
            }
            state.report.total = static_cast<std::uint64_t>(state.request.last_frame - state.request.first_frame) + 1;
            state.report_progress(context, {"render.prepare", {}, "frames", 0, state.report.total});
            std::unique_ptr<qcodex::exporting::Exporter> factory;
            if (!exports.create(state.request.exporter, factory, operation_failure)) {
                return false;
            }
            if (factory->descriptor().contract != "qcodex.rendered-frame" ||
                factory->descriptor().contract_version != 1) {
                operation_failure = diagnostics::Failure{
                    "export_contract_mismatch", "Offline rendering requires a rendered-frame output factory"};
                return false;
            }
            qcodex::exporting::Options options;
            if (!factory->parse(state.request.format_options, options, operation_failure)) {
                return false;
            }
            state.options = std::move(options);
            state.factory = std::move(factory);
            preview::RenderInput input;
            if (!std::visit([&](const auto &source) -> bool {
                using T = std::decay_t<decltype(source)>;
                if constexpr (std::is_same_v<T, preview::RenderInput>) {
                    input = source;
                    return true;
                } else if constexpr (std::is_same_v<T, AuthoredRenderSource>) {
                    qcodex::preview::RenderInput validation_value;
                    if (!preview::prepare_render_input(source.material,
                            source.shape,
                            state.request.settings,
                            backend,
                            validation_value,
                            operation_failure,
                            context.stop_token())) {
                        return false;
                    }
                    input = std::move(validation_value);
                    return true;

                } else {
                    qcodex::preview::RenderInput validation_value;
                    if (!preview::prepare_render_input(source,
                            state.request.settings,
                            catalog,
                            backend,
                            validation_value,
                            operation_failure,
                            context.stop_token())) {
                        return false;
                    }
                    input = std::move(validation_value);
                    return true;
                }
            }, state.request.source)) {
                return false;
            }
            if (!input.geometry.scene || input.geometry.scene->pipeline != state.request.backend) {
                operation_failure = {"render_pipeline_mismatch", "Frozen geometry belongs to another pipeline"};
                return false;
            }
            state.report.model_format = input.geometry.scene->model_format;
            state.report.installation_candidate = input.geometry.scene->installation_candidate.empty()
                ? "unknown"
                : input.geometry.scene->installation_candidate;
            state.report.effective_changelist = input.geometry.scene->effective_changelist;
            state.report.actual_renderer = state.request.backend->resolve_renderer(
                *input.geometry.scene, state.request.settings.renderer);
            state.report.lighting_source = state.request.settings.lights ? "explicit" :
                (input.geometry.scene->owns_lighting() ? "scene" : "preview");
            state.report.actual_pipeline = pipeline::name(input.geometry.scene->pipeline->kind());
            if (!preview::geometry_description_json(
                    preview::describe_geometry(input.geometry), state.report.scene_json, operation_failure)) {
                return false;
            }
            if (!preview::capture_settings_json(
                    state.request.settings, state.report.settings_json, operation_failure)) {
                return false;
            }
            state.report.exporter = state.factory->descriptor().id;
            if (state.request.playback) {
                const auto playback = state.request.playback;
                const auto inherited = input.verify;
                input.verify = [playback, inherited](diagnostics::Failure &operation_failure) -> bool {
                    if (inherited) {
                        if (!inherited(operation_failure)) {
                            return false;
                        }
                    }
                    if (!playback->scene->verify(operation_failure)) {
                        return false;
                    }

                    for (const auto &clip : playback->clips) {
                        if (clip.source) {
                            if (!clip.source->lease->verify(operation_failure)) {
                                return false;
                            }
                        }
                    }
                    return true;
                };
                input.evaluate = [workspace = std::make_shared<sequence::EvaluationWorkspace>(playback)](double time,
                                     std::shared_ptr<const pipeline::GeometryPose> &operation_output,
                                     diagnostics::Failure &operation_failure) {
                    return preview::evaluate_sequence_pose(
                        *workspace, static_cast<float>(time), false, operation_output, operation_failure);
                };
            } else if (state.request.animation) {
                if (!input.geometry.model_source || !input.geometry.model_source->model.skeleton) {
                    operation_failure = diagnostics::Failure{
                        "invalid_render_input", "Animation rendering requires a model document with a skeleton"};
                    return false;
                }
                const auto model = input.geometry.model_source;
                const auto animation = state.request.animation;
                const auto mode = state.request.animation_mode;
                const auto binding = animation::bind(animation->data.animation, *model->model.skeleton);
                if (!binding.identifier_hits) {
                    operation_failure = diagnostics::Failure{
                        "animation_binding_missing", "Animation has no exact model bone identifier matches"};
                    return false;
                }
                const auto inherited = input.verify;
                input.verify = [animation, inherited](diagnostics::Failure &operation_failure) -> bool {
                    if (inherited) {
                        if (!inherited(operation_failure)) {
                            return false;
                        }
                    }
                    return animation->lease->verify(operation_failure);
                };
                input.evaluate = [model, animation, binding, mode](double time,
                                     std::shared_ptr<const pipeline::GeometryPose> &operation_output,
                                     diagnostics::Failure &operation_failure) {
                    return preview::evaluate_model_pose(
                        *model, *animation, binding, mode, time, operation_output, operation_failure);
                };
            }
            state.input = std::move(input);
            state.report.preparation_ns =
                std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - preparing)
                    .count();
            return true;
        }
        jobs::Work<RenderReport> render_work(std::shared_ptr<Execution> state,
            jobs::Executor &executor,
            vulkan::SubmissionObserver &submissions,
            const exporting::Service &exports,
            const catalog::Service &catalog,
            std::shared_ptr<shader::CompilerCache> compilation,
            jobs::TaskContext context) {
            if (diagnostics::Failure prepared_failure;
                !initialize(*state, exports, catalog, compilation, executor, context, prepared_failure)) {
                auto completion_failure = prepared_failure;
                auto completed_report = state->finish(completion_failure);
                co_return tasks::Result<RenderReport>::partial(
                    std::move(completed_report), std::move(completion_failure));
            }
            const auto preparing_gpu = std::chrono::steady_clock::now();
            auto prepared = co_await preview::OfflineRenderer::prepare_async(std::move(state->input),
                state->request.settings,
                state->request.maximum_inflight_bytes,
                compilation,
                executor,
                state->request.validation,
                catalog,
                context.stop_token());
            if (!prepared) {
                auto failure = prepared.error();
                co_return tasks::Result<RenderReport>::partial(state->finish(failure), failure);
            }
            state->renderer = std::move(prepared).value();
            state->report.preparation_ns +=
                std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - preparing_gpu)
                    .count();
            for (;;) {
                if (state->report.frames.size() == state->report.total) {
                    co_return state->finish();
                }
                co_yield std::monostate{};
                if (context.stop_token().stop_requested()) {
                    auto completion_failure = diagnostics::cancellation_failure();
                    auto completed_report = state->finish(completion_failure);
                    co_return tasks::Result<RenderReport>::partial(
                        std::move(completed_report), std::move(completion_failure));
                }
                if (!state->frame_started) {
                    const auto time =
                        state->request.time_seconds + double(state->next) / state->request.frames_per_second;
                    if (diagnostics::Failure begun_failure;
                        !state->renderer->begin_frame(state->next, time, begun_failure, context.stop_token())) {
                        auto completion_failure = begun_failure;
                        auto completed_report = state->finish(completion_failure);
                        co_return tasks::Result<RenderReport>::partial(
                            std::move(completed_report), std::move(completion_failure));
                    }
                    state->frame_started = true;
                }
                std::optional<render::RenderedFrame> rendered_value;
                if (diagnostics::Failure rendered_failure;
                    !state->renderer->step(rendered_value, rendered_failure, context.stop_token())) {
                    auto completion_failure = rendered_failure;
                    auto completed_report = state->finish(completion_failure);
                    co_return tasks::Result<RenderReport>::partial(
                        std::move(completed_report), std::move(completion_failure));
                }
                state->samples = state->renderer->samples();
                state->report_progress(context,
                    {state->renderer->target_samples() ? "render.samples" : "render.frame",
                        std::to_string(state->next),
                        state->renderer->target_samples() ? "samples" : "frames",
                        state->renderer->target_samples() ? state->samples : state->report.frames.size(),
                        state->renderer->target_samples()
                            ? std::optional<std::uint64_t>(state->renderer->target_samples())
                            : state->report.total});
                if (!rendered_value) {
                    auto completed = co_await state->renderer->await_submission(submissions);
                    if (!completed) {
                        auto failure = completed.error();
                        co_return tasks::Result<RenderReport>::partial(state->finish(failure), failure);
                    }
                    continue;
                }
                auto frame = std::make_shared<const render::RenderedFrame>(std::move(*rendered_value));
                exporting::ExecuteRequest output;
                output.output = state->request.output;
                output.staging = state->request.output;
                output.settings = state->request.files;
                output.options = state->options;
                output.index = state->report.frames.size();
                output.total = state->report.total;
                output.stem = render_frame_stem(state->request.filename, frame->frame_number);
                state->report_progress(context,
                    {"render.encode",
                        std::to_string(frame->frame_number),
                        "frames",
                        state->report.frames.size(),
                        state->report.total});
                auto result = co_await executor.launch(jobs::Lane::cpu,
                    "background",
                    [state, frame, output = std::move(output), operation = context](
                        jobs::TaskContext &child_context) -> tasks::Result<exporting::Exported> {
                    jobs::ExecutionScope association(operation);
                    qcodex::exporting::Exported validation_value;
                    if (diagnostics::Failure validation_failure;
                        !state->factory->execute(exporting::FrameData{frame,
                                                     [state](diagnostics::Failure &operation_failure) -> bool {
                        return state->renderer->verify(operation_failure);
                    }},
                            output,
                            validation_value,
                            validation_failure,
                            child_context.stop_token())) {
                        return validation_failure;
                    }
                    return validation_value;
                },
                    jobs::Priority::background);
                if (!result) {
                    auto completion_failure = result.error();
                    auto completed_report = state->finish(completion_failure);
                    co_return tasks::Result<RenderReport>::partial(
                        std::move(completed_report), std::move(completion_failure));
                }
                const auto *publication = std::any_cast<exporting::RenderedImageDetails>(&result.value().details);
                if (!publication) {
                    diagnostics::Failure failure{
                        "invalid_export", "The rendered image exporter did not return publication details"};
                    auto completed_report = state->finish(failure);
                    co_return tasks::Result<RenderReport>::partial(std::move(completed_report), std::move(failure));
                }
                const bool skipped = publication->skipped;
                state->report.recorded_display = state->renderer->recorded_display();
                state->report.published += !skipped;
                state->report.skipped += skipped;
                state->report.frames.push_back({frame->frame_number,
                    frame->time_seconds,
                    result.value().output,
                    skipped,
                    state->samples,
                    frame->measurements,
                    *publication,
                    frame->denoising});
                context.step({"render.published",
                    "",
                    {"render.published", {}, "frames", state->report.frames.size(), state->report.total}});
                if (state->next < state->request.last_frame) {
                    ++state->next;
                }
                state->frame_started = false;
                state->report_progress(context,
                    {"render.published",
                        std::to_string(frame->frame_number),
                        "frames",
                        state->report.frames.size(),
                        state->report.total});
            }
        }
    } // namespace
    OfflineRendering::OfflineRendering(jobs::Executor &executor,
        const exporting::Service &exports,
        const catalog::Service &catalog,
        std::shared_ptr<shader::CompilerCache> compilation)
        : executor(executor), exports(exports), catalog(catalog), compilation(std::move(compilation)),
          tasks(executor, jobs::Lane::backend) {}
    jobs::Task<RenderReport> OfflineRendering::start_async(
        RenderRequest request, std::function<void(const NotificationProgress &)> progress) {
        auto state = std::make_shared<Execution>();
        state->request = std::move(request);
        state->progress = std::move(progress);
        state->next = state->request.first_frame;
        return tasks.launch("render", [this, state](jobs::TaskContext context) {
            return render_work(state, executor, submissions, exports, catalog, compilation, context);
        }, jobs::Priority::background);
    }
    bool render_report_json(const RenderReport &report, std::string &output, diagnostics::Failure &failure) {
        render_documents::Report document;
        document.scene = glz::raw_json{report.scene_json};
        document.settings = glz::raw_json{report.settings_json};
        document.model_format = report.model_format;
        document.installation_candidate = report.installation_candidate;
        document.effective_changelist = report.effective_changelist;
        document.actual_pipeline = report.actual_pipeline;
        document.actual_renderer = report.actual_renderer;
        document.lighting_source = report.lighting_source;
        document.recorded_display = report.recorded_display;
        document.exporter = report.exporter;
        document.total = report.total;
        document.preparation_ns = report.preparation_ns;
        document.published = report.published;
        document.skipped = report.skipped;
        document.cancelled = report.cancelled;
        for (const auto &frame : report.frames) {
            render_documents::Frame item;
            item.frame = frame.frame;
            item.time_seconds = frame.time_seconds;
            if (!io::encode_path(frame.output, item.path, failure)) {
                return false;
            }
            item.skipped = frame.skipped;
            item.samples = frame.samples;
            const auto &d = frame.denoising;
            item.denoising = {std::string(render::denoiser_name(d.requested)),
                d.actual ? std::string(render::denoiser_name(*d.actual)) : "",
                std::string(render::denoise_state_name(d.state)),
                d.samples,
                d.enqueue_ns,
                d.filter_ns,
                d.sampling_ns,
                d.interop_ns,
                d.display_ns};
            const auto &m = frame.measurements;
            item.timings = {m.pose_ns,
                m.record_ns,
                m.submit_ns,
                m.wait_ns,
                m.readback_ns,
                m.gpu_render_ns,
                m.gpu_upload_ns,
                m.gpu_readback_ns,
                frame.publication.png_encode_ns,
                frame.publication.publish_ns};
            document.frames.push_back(std::move(item));
        }
        document.status = report.cancelled ? "cancelled" : report.failure ? "failed" : "completed";
        if (report.failure) {
            document.failure =
                render_documents::Failure{report.failure->code, localization::render(report.failure->message, "en")};
        }
        std::string text;
        if (const auto error = glz::write<render_documents::WriteOptions{}>(document, text); error) {
            failure = {"invalid_render_report", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text); error) {
            failure = {"invalid_render_report", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }
} // namespace qcodex::application
