#include "update_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <QLocale>

namespace qcodex::desktop {
    UpdateController::UpdateController(jobs::Executor &jobs, std::filesystem::path data_root, std::string version)
        : layout(update::installed_layout()), data_root(std::move(data_root)), current(std::move(version)),
          scope(jobs, jobs::Lane::io) {
        refresh.setInterval(160);
        connect(&refresh, &QTimer::timeout, this, [this] {
            const auto stage = task.view().snapshot().progress.stage_id;
            if (!stage.empty()) {
                phase_id = QString::fromStdString(stage);
            }
            emit changed();
        });
    }

    UpdateController::~UpdateController() {
        scope.shutdown();
    }

    double UpdateController::progress() const {
        if (!running) {
            return -1;
        }
        const auto value = task.view().snapshot().progress;
        return value.total && *value.total ? double(value.completed) / double(*value.total) : -1;
    }

    QString UpdateController::version() const {
        return selected ? QString::fromStdString(selected->version) : QString{};
    }

    QString UpdateController::size() const {
        return selected ? QLocale().formattedDataSize(static_cast<qint64>(selected->size)) : QString{};
    }

    QUrl UpdateController::releasePage() const {
        return selected ? QUrl(QString::fromStdString(selected->page_url)) : QUrl{};
    }

    void UpdateController::check() {
        start({}, false);
    }

    void UpdateController::choose(const QUrl &url) {
        if (managed() && url.isLocalFile()) {
            start(std::filesystem::path(url.toLocalFile().toStdWString()), false);
        }
    }

    void UpdateController::download() {
        if (managed() && selected) {
            start({}, true);
        }
    }

    void UpdateController::cancel() {
        task.cancel();
    }

    bool UpdateController::commitClose(bool chinese) {
        if (!armed) {
            return true;
        }
        update::Handle updater;
        diagnostics::Failure failure;
        if (!update::start_updater(layout, selected->version, data_root, chinese, updater, failure)) {
            phase_id = QStringLiteral("ui.UpdateDialog.failed");
            error_text = ui_text(failure.message);
            emit changed();
            return false;
        }
        return true;
    }

    void UpdateController::start(std::filesystem::path local, bool download) {
        if (busy()) {
            return;
        }
        running = true;
        prepared = false;
        error_text.clear();
        phase_id =
            download ? QStringLiteral("ui.UpdateDialog.downloading") : QStringLiteral("ui.UpdateDialog.checking");
        task = scope.launch("Check or prepare a QCoDex update",
            [layout = this->layout,
                current = this->current,
                known = releases,
                selected = this->selected,
                local = std::move(local),
                download](jobs::TaskContext &context) mutable -> tasks::Result<Report> {
            Report result;
            diagnostics::Failure failure;
            const auto stop = context.stop_token();
            if (!download && (local.empty() || known.empty()) &&
                !application::newer_releases(current, known, result.missing_package, failure, stop)) {
                return failure;
            }
            result.releases = std::move(known);
            if (!download && local.empty()) {
                if (!result.releases.empty()) {
                    const auto &release = result.releases.front();
                    if (update::package_prepared(layout, release.version, release.sha256)) {
                        result.prepared = release;
                    }
                }
                return result;
            }
            if (!download) {
                application::ReleasePackage match;
                if (!application::match_release_archive(local, result.releases, match, failure, stop)) {
                    return failure;
                }
                selected = std::move(match);
            }
            std::error_code error;
            std::filesystem::create_directories(layout.state(), error);
            if (error) {
                return diagnostics::Failure{"update_staging", error.message()};
            }
            if (download) {
                local = layout.state() / (selected->version + "-" + selected->sha256 + ".zip");
                if (!application::download_release(*selected, local, [&](auto done, auto total) {
                    context.report({"ui.UpdateDialog.downloading", {}, "bytes", done, total});
                }, failure, stop)) {
                    return failure;
                }
            }
            context.report({"ui.UpdateDialog.preparing", {}});
            if (!update::prepare_package(
                    layout, selected->version, local, selected->size, selected->sha256, [&](auto done, auto total) {
                context.report({"ui.UpdateDialog.preparing", {}, "files", done, total});
            }, failure, stop)) {
                return failure;
            }
            result.prepared = std::move(selected);
            if (download) {
                std::filesystem::remove(local, error);
            }
            return result;
        });
        refresh.start();
        consume_gui(task, this, [this](const tasks::Result<Report> &result) {
            refresh.stop();
            running = false;
            if (!result) {
                const auto &failure = result.error();
                phase_id = failure.kind == diagnostics::FailureKind::cancelled || failure.code == "cancelled"
                    ? QStringLiteral("ui.UpdateDialog.cancelled")
                    : QStringLiteral("ui.UpdateDialog.failed");
                error_text = ui_text(failure.message);
            } else {
                releases = result.value().releases;
                prepared = result.value().prepared.has_value();
                selected = prepared    ? result.value().prepared
                    : releases.empty() ? std::nullopt
                                       : std::optional(releases.front());
                phase_id = prepared                  ? QStringLiteral("ui.UpdateDialog.ready")
                    : selected                       ? QStringLiteral("ui.UpdateDialog.available")
                    : result.value().missing_package ? QStringLiteral("ui.UpdateDialog.no_package")
                                                     : QStringLiteral("ui.UpdateDialog.current");
            }
            emit changed();
        });
        emit changed();
    }
}
