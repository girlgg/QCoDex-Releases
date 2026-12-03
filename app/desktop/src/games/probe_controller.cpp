#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "probe_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <QDir>
#include <QMetaObject>
#include <algorithm>
#include <mutex>
#include <optional>

namespace qcodex::desktop {
    namespace {
        QString path_label(const std::filesystem::path &path) {
            auto value = QString::fromStdWString(path.native());
            if (value.startsWith(QStringLiteral("\\\\?\\UNC\\"))) {
                value = QStringLiteral("\\\\") + value.mid(8);
            } else if (value.startsWith(QStringLiteral("\\\\?\\"))) {
                value = value.mid(4);
            }
            return QDir::toNativeSeparators(value);
        }
    }
    ProbeController::ProbeController(const sources::ResourceService &games, jobs::Executor &jobs, QObject *parent)
        : QObject(parent), games(games), jobs(jobs) {}
    ProbeController::~ProbeController() {
        for (const auto &task : this->tasks) {
            task.cancel();
        }
        for (const auto &task : this->tasks) {
            task.wait();
        }
    }

    void ProbeController::start(const QUrl &location) {
        current.cancel();
        ++this->generation;
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
        is_busy = false;
        cancellation_requested = false;
        current_progress = -1;
        current_installation.clear();
        failure_code.clear();
        if (!location.isLocalFile() || location.toLocalFile().isEmpty()) {
            status_text = QStringLiteral("failed");
            failure_code = QStringLiteral("invalid_path");
            message_text = qcodex::desktop::ui_message("message.probe-controller.select_a_local_ff_fp_asset_file");
            emit changed();
            return;
        }
        const auto generation = this->generation;
        const auto path = std::filesystem::path(location.toLocalFile().toStdWString());
        const auto notice = application::Notification::CreateProgress(
            ui_message("message.probe-controller.identify_installation", {path_label(path.filename())}).value());
        const auto task = jobs.launch(jobs::Lane::io,
            "background",
            [notice, path, service = &games](jobs::TaskContext &context) -> tasks::Result<source::SourceContext> {
            source::SourceContext prepared;
            if (diagnostics::Failure failure; !service->probe(
                    path, prepared, failure, context.stop_token(), [notice](const source::ProbeProgress &progress) {
                report_notification(notice,
                    {progress.phase == source::ProbePhase::inspecting ? "inspect" : "probe",
                        {},
                        "files",
                        progress.completed,
                        progress.total ? std::optional(progress.total) : std::nullopt});
            })) {
                return failure;
            }
            return prepared;
        });
        current = task.view();
        tasks.push_back(current);
        observe_job(notice, task.view());
        progress_updates = std::make_unique<NotificationUpdates>(this, [this, notice, generation](const auto &) {
            if (!is_busy || generation != this->generation) {
                return;
            }
            const auto value = notice->Snapshot().progress;
            current_progress =
                value.total && *value.total ? std::min(1., double(value.completed) / double(*value.total)) : -1.;
            emit changed();
        }, notice->Snapshot().id);
        consume_gui(
            task, this, [this, generation, notice, control = task.view()](tasks::Result<source::SourceContext> result) {
            complete_notification(
                notice, result ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(result.error()));
            finish(generation, std::move(result), control.outcome());
        });
        is_busy = true;
        status_text = QStringLiteral("running");
        message_text = qcodex::desktop::ui_message("message.probe-controller.reading_asset_format_header_2");
        emit changed();
    }
    void ProbeController::cancel() {
        if (!is_busy || cancellation_requested) {
            return;
        }
        cancellation_requested = true;
        current.cancel();
        message_text = qcodex::desktop::ui_message("ui.Main.cancelling");
        emit changed();
    }
    void ProbeController::finish(
        std::uint64_t generation, tasks::Result<source::SourceContext> result, const jobs::Outcome &outcome) {
        if (generation != this->generation) {
            return;
        }
        progress_updates.reset();
        is_busy = false;
        if (outcome.state == jobs::State::cancelled) {
            status_text = QStringLiteral("cancelled");
            message_text = qcodex::desktop::ui_message("message.probe-controller.identification_cancelled");
        } else if (outcome.state == jobs::State::succeeded && result) {
            const auto &value = result.value();
            is_identified = value;
            current_installation = {{QStringLiteral("provider"), QString::fromStdString(value.identity.provider_id)},
                {QStringLiteral("game"), QString::fromStdString(value.identity.family_id)},
                {QStringLiteral("build"), QString::fromStdString(value.identity.format_version)},
                {QStringLiteral("input"), path_label(value.input)},
                {QStringLiteral("assetRoot"), path_label(value.asset_root)}};
            status_text = QStringLiteral("succeeded");
            message_text = qcodex::desktop::ui_message(
                "message.probe-controller.asset_identified_build_and_browse_its_catalog_on_the_assets_page");
            current_progress = 1;
            emit identified();
        } else {
            status_text = QStringLiteral("failed");
            failure_code = QStringLiteral("internal_error");
            message_text = qcodex::desktop::ui_message("message.probe-controller.asset_identification_failed");
            if (outcome.failure) {
                failure_code = QString::fromStdString(outcome.failure->code);
                message_text = task_error(outcome, {}, false);
            }
        }
        emit changed();
    }
}
