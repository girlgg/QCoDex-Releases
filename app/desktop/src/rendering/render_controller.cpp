#include "render_controller.hpp"
#include "viewport_item.hpp"
#include "tasks/transfer_tasks.hpp"
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include <QJsonDocument>
#include <QUrl>
#include <algorithm>
namespace qcodex::desktop {
    RenderController::RenderController(jobs::Executor &executor,
        const exporting::Service &exports,
        const catalog::Service &catalog,
        std::shared_ptr<const materials::Compiler> compiler,
        std::shared_ptr<shader::CompilerCache> compilation)
        : compiler(std::move(compiler)), compilation(std::move(compilation)),
          rendering(executor, exports, catalog, *this->compiler, this->compilation) {}
    RenderController::~RenderController() = default;
    bool RenderController::prepare_request(ViewportItem &viewport,
        const QVariantMap &options,
        application::RenderRequest &request,
        diagnostics::Failure &failure) const {
        const auto width = options.value("width", 1920).toUInt();
        const auto height = options.value("height", 1080).toUInt();
        if (!width || !height || width > 16384 || height > 16384) {
            failure = {"invalid_render_request", "Render dimensions must be 1-16384"};
            return false;
        }
        preview::RenderInput input;
        if (!viewport.freeze_render_input(width, height, input, failure)) {
            return false;
        }
        request.source = std::move(input);
        const QUrl directory(options.value("directory").toString());
        const auto path = directory.isLocalFile() ? directory.toLocalFile() : options.value("directory").toString();
        request.output = std::filesystem::path(path.toStdWString());
        request.first_frame = options.value("firstFrame", 0).toLongLong();
        request.last_frame = options.value("lastFrame", 0).toLongLong();
        request.time_seconds = options.value("time", 0.).toDouble();
        request.frames_per_second = options.value("fps", 30.).toDouble();
        request.filename = options.value("filename", "frame_{frame}").toString().toStdString();
        const auto existing = options.value("existing", 1).toInt();
        if (existing < 0 || existing > 3) {
            failure = {"invalid_render_request", "Invalid existing file policy"};
            return false;
        }
        request.files.existing = static_cast<exporting::ExistingFiles>(existing);
        const auto technique = options.value("technique", viewport.render_technique()).toInt();
        if (technique != 0 && technique != 2 && technique != 3) {
            failure = {"invalid_render_request",
                technique == 1 ? "ray_traced_ao has been removed; select forward, deferred or path_tracing"
                               : "Unknown render technique"};
            return false;
        }
        request.settings.width = width;
        request.settings.height = height;
        request.settings.technique = static_cast<render::Technique>(technique);
        request.settings.path_samples = options.value("samples", 64).toUInt();
        request.settings.path_max_depth = options.value("maxDepth", 8).toUInt();
        request.settings.flags = viewport.display_flags();
        request.settings.denoise = viewport.denoise_options();
        if (options.contains("denoiseEnabled")) {
            request.settings.denoise.enabled = options.value("denoiseEnabled").toBool();
        }
        if (options.contains("denoiser")) {
            const auto kind = options.value("denoiser").toString();
            if (kind != QStringLiteral("oidn") && kind != QStringLiteral("optix")) {
                failure = {"invalid_render_request", "Unknown denoiser"};
                return false;
            }
            request.settings.denoise.kind =
                kind == QStringLiteral("optix") ? render::DenoiserKind::optix : render::DenoiserKind::oidn;
        }
        return application::validate_render_request(request, failure);
    }
    QString RenderController::start(ViewportItem &viewport, const QVariantMap &options) {
        application::RenderRequest request;
        if (diagnostics::Failure failure; !prepare_request(viewport, options, request, failure)) {
            error_text = ui_text(failure.message);
            emit changed();
            return {};
        }
        error_text.clear();
        last_result.clear();
        const auto notice = application::Notification::CreateProgress(ui_message("ui.render.output_task").value());
        auto task = rendering.start_async(std::move(request), [notice](const application::NotificationProgress &value) {
            notice->UpdateProgress(value);
            if (value.stage_id == "render.published") {
                notice->UpdateStep({value.stage_id, {}, value});
            }
        });
        observe_job(notice, task.view());
        consume_gui(task, this, [this, notice](tasks::Result<application::RenderReport> result) {
            if (!result) {
                complete_notification(notice, task_failure(result.error()));
            } else if (result.value().failure) {
                notice->Fail(*result.value().failure);
            } else if (result.value().cancelled) {
                notice->Cancelled();
            } else {
                notice->Complete();
            }
            if (!result.has_value()) {
                error_text = ui_text(result.error().message);
            } else {
                std::string json_value;
                diagnostics::Failure json_failure;
                const bool json = application::render_report_json(result.value(), json_value, json_failure);
                if (json) {
                    last_result = QJsonDocument::fromJson(QByteArray::fromStdString(json_value)).toVariant().toMap();
                } else {
                    error_text = ui_text(json_failure.message);
                }
            }
            emit changed();
        });
        emit changed();
        return QString::number(task.id());
    }
} // namespace qcodex::desktop
