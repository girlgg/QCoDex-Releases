#include "tasks/outcome.hpp"
#include <qcodex/application/catalog_loading.hpp>
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "file_names_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <QMetaObject>
#include <algorithm>
#include <mutex>

namespace qcodex::desktop {
    namespace {
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString text(const char *value) {
            return QString::fromUtf8(value);
        }
        QString text(const std::string &value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        UiText failure(const std::optional<diagnostics::Failure> &failure) {
            return task_error(
                failure, qcodex::desktop::ui_message("message.file-names-controller.name_task_did_not_complete"));
        }
        UiText audit_summary(const names::ImportStatus &report) {
            if (report.envelopes.empty()) {
                return qcodex::desktop::ui_message("message.file-names-controller.no_imported_names");
            }
            std::uint64_t current = 0, stale = 0;
            for (const auto &group : report.envelopes) {
                current += group.accepted;
                stale += group.rejected;
            }
            const auto &latest = report.envelopes.back();
            auto summary = qcodex::desktop::ui_message(
                "message.file-names-controller.current_imported_names", {report.envelopes.size(), current, stale});
            if (!latest.failures.empty()) {
                const auto &value = latest.failures.front();
                summary += qcodex::desktop::ui_message(
                    "message.file-names-controller.failed", {text(value.outcome), text(value.detail)});
            }
            return summary;
        }
        UiText report_summary(const asset::NameIndexReport &report) {
            auto value = qcodex::desktop::ui_message("message.file-names-controller.names_read_failed_processed_reused",
                {report.cancelled ? qcodex::desktop::ui_message("message.transfer-tasks.cancelled")
                                  : qcodex::desktop::ui_message("ui.Main.ready"),
                    report.named,
                    report.failed,
                    report.processed,
                    report.reused});
            for (const auto &error : report.failures) {
                value += "\n" + text(error.source_id) +
                    (error.object_key ? " / " + text(*error.object_key) : QString{}) + "：" + text(error.code) + " · " +
                    text(error.message);
            }
            return value;
        }
    }

    FileNamesController::FileNamesController(
        const catalog::Service &service, names::ImportStatusReader audit, jobs::Executor &jobs, QObject *parent)
        : QObject(parent), service(service), audit_reader(std::move(audit)), jobs(jobs),
          name_tasks(jobs, jobs::Lane::io) {}
    FileNamesController::~FileNamesController() {
        prepare_close();
        for (const auto &task : handles) {
            task.cancel();
        }
        for (const auto &task : handles) {
            task.wait();
        }
    }
    void FileNamesController::reap() {
        std::erase_if(handles, [](const auto &task) {
            return task.ready();
        });
    }
    void FileNamesController::clear_pending() {
        pending_count = retry_count = false;
    }
    void FileNamesController::set_installation(std::optional<source::SourceContext> installation) {
        ++this->epoch;
        ++audit_epoch;
        this->current.cancel();
        audit_task.cancel();
        clear_pending();
        this->installation = std::move(installation);
        this->inputs.clear();
        this->ready = inputs_known = blocked = is_paused = failed_count = closing = false;
        status_text.clear();
        import_summary_text.clear();
        audit_error_text.clear();
        last_run_time.clear();
        is_available = false;
        if (this->installation) {
            bool available_value;
            diagnostics::Failure available_failure;
            const bool available =
                this->service.name_index_available(*this->installation, available_value, available_failure);
            if (available) {
                is_available = available_value;
            } else {
                failed_count = true;
                status_text = failure(available_failure);
            }
        }
        emit changed();
    }
    void FileNamesController::catalog_busy(bool value) {
        if (blocked == value) {
            return;
        }
        blocked = value;
        if (value) {
            this->ready = false;
            if (is_busy) {
                ++this->epoch;
                this->current.cancel();
                if (is_available && !is_paused && !closing) {
                    queue(false);
                }
            }
        }
        emit changed();
    }
    void FileNamesController::sources_ready(std::span<const catalog::CatalogSource> sources, bool automatic) {
        if (!this->installation || blocked || closing) {
            return;
        }
        std::vector<std::pair<std::string, std::uint64_t>> inputs;
        for (const auto &source : sources) {
            inputs.emplace_back(source.id, source.generation);
        }
        std::ranges::sort(inputs);
        const bool changed_inputs = !inputs_known || inputs != this->inputs;
        this->inputs = std::move(inputs);
        inputs_known = true;
        this->ready = !this->inputs.empty();
        if (!this->ready) {
            clear_pending();
            status_text = qcodex::desktop::ui_message(
                "message.file-names-controller.the_catalog_has_no_sources_eligible_for_name_updates");
        }
        if (!changed_inputs) {
            start();
            emit changed();
            return;
        }
        ++this->epoch;
        this->current.cancel();
        read_audit();
        if (automatic && is_available && this->ready && !is_paused) {
            queue(false);
        }
        start();
        emit changed();
    }
    void FileNamesController::sources_indexed(
        std::span<const catalog::CatalogSource> sources, const asset::NameIndexReport &report) {
        if (!this->installation || closing) {
            return;
        }
        ++this->epoch;
        this->current.cancel();
        clear_pending();
        this->inputs.clear();
        for (const auto &source : sources) {
            this->inputs.emplace_back(source.id, source.generation);
        }
        std::ranges::sort(this->inputs);
        inputs_known = true;
        this->ready = !this->inputs.empty();
        is_paused = report.cancelled;
        failed_count = report.failed != 0;
        status_text = report_summary(report);
        last_run_time = {{"processed", qulonglong(report.processed)},
            {"reused", qulonglong(report.reused)},
            {"changed", qulonglong(report.changed)},
            {"totalMs", report.total_ms},
            {"targetsMs", report.targets_ms},
            {"observeWorkMs", report.observe_ms},
            {"readWorkMs", report.read_ms},
            {"publishMs", report.publish_ms},
            {"validateMs", report.validate_ms},
            {"evidenceMs", report.evidence_ms},
            {"resolveMs", report.resolve_ms},
            {"verifyMs", report.verify_ms},
            {"commitMs", report.commit_ms},
            {"checkpointMs", report.checkpoint_ms},
            {"queueWaitWorkMs", report.queue_wait_ms},
            {"writerWaitMs", report.writer_wait_ms},
            {"transportWorkMs", report.transport_work_ms},
            {"inputHashWorkMs", report.input_hash_work_ms},
            {"patchWorkMs", report.patch_work_ms},
            {"directoryWorkMs", report.directory_work_ms}};
        read_audit();
        emit changed();
    }
    void FileNamesController::queue(bool retry) {
        if (!this->installation || !is_available || closing) {
            return;
        }
        retry_count |= retry;
        pending_count = true;
        if (!is_busy) {
            status_text = blocked ? ui_message("message.file-names-controller.waiting_for_source_scan_to_finish")
                : !this->ready    ? ui_message("message.file-names-controller.waiting_for_source_catalog")
                                  : ui_message("message.file-names-controller.preparing_name_index");
        }
    }
    void FileNamesController::request(bool retry) {
        if (!this->installation || !is_available || closing) {
            return;
        }
        is_paused = false;
        if (is_busy && current.valid() && current.snapshot().pausable) {
            current.resume();
            emit changed();
            return;
        }
        queue(retry);
        start();
        emit changed();
    }
    void FileNamesController::toggle() {
        if (!is_paused && (is_busy || pending_count)) {
            pause();
        } else {
            request();
        }
    }
    void FileNamesController::pause() {
        is_paused = true;
        clear_pending();
        current.pause();
        status_text = is_busy ? ui_message("message.file-names-controller.pausing_name_update")
                              : ui_message("message.file-names-controller.name_update_paused");
        emit changed();
    }
    void FileNamesController::prepare_close() {
        if (closing) {
            return;
        }
        resume_paused = is_paused;
        closing = true;
        blocked = false;
        ++this->epoch;
        ++audit_epoch;
        progress_updates.reset();
        clear_pending();
        this->current.cancel();
        audit_task.cancel();
    }
    void FileNamesController::resume() {
        if (!closing) {
            return;
        }
        closing = false;
        is_paused = resume_paused;
        if (!is_paused) {
            request();
        } else {
            emit changed();
        }
    }
    void FileNamesController::start() {
        if (closing || is_paused || blocked || is_busy || !pending_count || !this->ready || !this->installation ||
            !is_available) {
            return;
        }
        reap();
        const auto epoch = this->epoch;
        const auto retry = retry_count;
        pending_count = retry_count = false;
        is_busy = true;
        failed_count = false;
        active_epoch = epoch;
        task_paused = false;
        status_text = ui_message("message.file-names-controller.reading_in_file_names");
        const auto notice = application::Notification::CreateProgress(
            ui_message(retry ? "message.file-names-controller.retry_asset_name_update"
                             : "message.file-names-controller.update_asset_names")
                .value());
        const auto task = name_tasks.launch("catalog.index_file_names",
            [notice, service = &service, request = catalog::NameIndexRequest{*installation, retry}](
                jobs::TaskContext context) mutable {
            return service->index_names(
                std::move(request), context.stop_token(), [notice](const catalog::CatalogProgress &value) {
                report_notification(notice, {value.phase, value.current, "items", value.completed, value.total});
            }, [context] {
                return context.checkpoint();
            });
        });
        current = task.view();
        handles.push_back(current);
        observe_job(notice, task.view());
        progress_updates = std::make_unique<NotificationUpdates>(this, [this, notice](const auto &) {
            if (!current.valid() || active_epoch != this->epoch || closing) {
                return;
            }
            const auto value = notice->Snapshot();
            task_paused = value.activity.paused;
            if (value.activity.paused) {
                is_paused = true;
                status_text = ui_message("message.file-names-controller.name_update_paused");
            } else if (value.activity.pause_requested) {
                is_paused = true;
                status_text = ui_message("message.file-names-controller.pausing_name_update");
            } else if (!value.progress.stage_id.empty()) {
                is_paused = false;
                status_text = ui_message("message.file-names-controller.names",
                    {value.progress.completed, value.progress.total.value_or(0), text(value.progress.detail)});
            }
            emit changed();
        }, notice->Snapshot().id);
        consume_gui(
            task, this, [this, epoch, notice, control = task.view()](tasks::Result<asset::NameIndexReport> result) {
            if (!result) {
                complete_notification(notice, task_failure(result.error()));
            } else {
                const auto &report = result.value();
                const auto detail = report_summary(report).value();
                if (report.cancelled) {
                    notice->Cancelled(detail);
                } else if (report.failure) {
                    notice->Fail(*report.failure, detail);
                } else if (report.failed) {
                    notice->Fail({"name_index_failed", detail}, detail);
                } else {
                    notice->Complete(detail);
                }
            }
            progress_updates.reset();
            is_busy = false;
            const auto outcome = control.outcome();
            if (!closing && epoch == this->epoch) {
                is_paused = outcome.state == jobs::State::cancelled && !pending_count;
                failed_count = outcome.state == jobs::State::failed;
                status_text = result.has_value() ? report_summary(result.value()) : failure(outcome.failure);
                if (result.has_value()) {
                    const auto &report = result.value();
                    last_run_time = {{"processed", qulonglong(report.processed)},
                        {"reused", qulonglong(report.reused)},
                        {"changed", qulonglong(report.changed)},
                        {"totalMs", report.total_ms}};
                    if (!pending_count && report.changed) {
                        emit namesChanged();
                    }
                }
                read_audit();
            }
            start();
            emit changed();
        });
        emit changed();
    }
    void FileNamesController::read_audit() {
        if (!this->installation || closing) {
            return;
        }
        reap();
        audit_task.cancel();
        const auto epoch = ++audit_epoch;
        const auto installation = *this->installation;
        const auto task = this->jobs.launch(jobs::Lane::io,
            "background",
            [reader = audit_reader, installation](
                jobs::TaskContext &context) -> tasks::Result<std::optional<names::ImportStatus>> {
            std::optional<names::ImportStatus> status;
            if (diagnostics::Failure failure; !reader(installation, context.stop_token(), status, failure)) {
                return failure;
            }
            return status;
        });
        audit_task = task.view();
        handles.push_back(audit_task);
        consume_gui(task, this, [this, epoch](tasks::Result<std::optional<names::ImportStatus>> result) {
            if (closing || epoch != audit_epoch) {
                return;
            }
            if (!result && result.error().kind == diagnostics::FailureKind::cancelled) {
                return;
            }
            import_summary_text.clear();
            audit_error_text.clear();
            if (result) {
                if (result.value()) {
                    import_summary_text = audit_summary(*result.value());
                }
            } else {
                audit_error_text = ui_message(
                    "message.file-names-controller.could_not_read_import_status", {text(result.error().message)});
            }
            emit changed();
        });
    }
}
