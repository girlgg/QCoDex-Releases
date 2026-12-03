#include <qcodex/application/sources.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "library_controller.hpp"
#include "shell/preferences.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <mutex>
#include <utility>
#include <QVariantMap>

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
        UiText failure(const std::optional<diagnostics::Failure> &failure, QString &code) {
            if (!failure) {
                return {};
            }
            code = QString::fromStdString(failure->code);
            return task_error(failure);
        }
        localization::Text stage(const source::LibraryProgress &value) {
            return value.stage == "save"
                ? qcodex::localization::message("message.library-controller.saving_installation_folder")
                : value.stage == "scan"
                ? qcodex::localization::message("message.library-controller.scanning_installation_folder")
                : qcodex::localization::message("message.library-controller.identifying_asset_format");
        }
        bool same_record(const source::Registration &a, const source::Registration &b) {
            const auto &x = a.installation;
            const auto &y = b.installation;
            return a.id == b.id && a.revision == b.revision && x == y;
        }
    }
    LibraryController::LibraryController(const sources::Library &service,
        cache::ICache &memory,
        jobs::Executor &executor,
        Preferences &preferences,
        QObject *parent)
        : QObject(parent), service(service), memory(memory), executor(executor), preferences(preferences) {}

    LibraryController::~LibraryController() {
        cancel();
        for (const auto &job : this->jobs) {
            job.wait();
        }
    }
    void LibraryController::use_catalog_binding(
        const source::SourceContext &previous, const source::SourceContext &refreshed) {
        if (is_busy || suppress_activation || !active_installation || active_installation->installation != previous) {
            return;
        }
        active_installation->installation = refreshed;
        emit installationChanged(true);
    }
    void LibraryController::restore() {
        run(Operation::restore, preferences.last_source_id(), preferences.last_source_path());
    }
    void LibraryController::reload() {
        run(Operation::load);
    }
    void LibraryController::add(const QUrl &path) {
        if (!path.isLocalFile() || path.toLocalFile().isEmpty()) {
            this->error = "invalid_path";
            message_text = qcodex::desktop::ui_message("message.library-controller.select_a_local_game_folder");
            emit changed();
            return;
        }
        run(Operation::add, {}, std::filesystem::path(path.toLocalFile().toStdWString()));
    }
    void LibraryController::choose(const QString &id) {
        run(Operation::select, id.toStdString());
    }
    void LibraryController::update(const QString &id) {
        run(Operation::update, id.toStdString());
    }
    void LibraryController::relocate(const QString &id, const QUrl &path) {
        if (!path.isLocalFile() || path.toLocalFile().isEmpty()) {
            this->error = "invalid_path";
            message_text = qcodex::desktop::ui_message("message.library-controller.select_a_local_game_folder");
            emit changed();
            return;
        }
        run(Operation::relocate, id.toStdString(), std::filesystem::path(path.toLocalFile().toStdWString()));
    }
    void LibraryController::remove(const QString &id) {
        run(Operation::remove, id.toStdString());
    }
    void LibraryController::rename(const QString &id, const QString &name) {
        run(Operation::rename, id.toStdString(), {}, name.toUtf8().toStdString());
    }
    void LibraryController::cancel() {
        if (!is_busy || !can_cancel) {
            return;
        }
        current.cancel();
        message_text = qcodex::desktop::ui_message("message.library-controller.cancelling_resource_library_operation");
        emit changed();
    }
    void LibraryController::prepareClose() {
        suppress_activation = true;
        cancel();
    }
    void LibraryController::resume() {
        suppress_activation = false;
        if (std::exchange(pending_activation, false)) {
            emit installationChanged(active_installation && active_installation->indexed_only);
        }
    }
    void LibraryController::run(Operation operation, std::string id, std::filesystem::path path, std::string name) {
        if (is_busy || suppress_activation) {
            return;
        }
        std::erase_if(this->jobs, [](const auto &job) {
            return job.ready();
        });
        is_busy = true;
        can_cancel = operation != Operation::remove;
        current_progress = -1;
        this->error.clear();
        const auto title = operation == Operation::load
            ? qcodex::desktop::ui_message("message.library-controller.load_resource_library")
            : operation == Operation::add
            ? qcodex::desktop::ui_message("message.library-controller.register_asset_source")
            : operation == Operation::select || operation == Operation::restore
            ? qcodex::desktop::ui_message("message.library-controller.select_asset_source")
            : operation == Operation::update
            ? qcodex::desktop::ui_message("message.library-controller.update_asset_source_registration")
            : operation == Operation::relocate
            ? qcodex::desktop::ui_message("message.library-controller.relocate_installation_folder")
            : operation == Operation::rename
            ? qcodex::desktop::ui_message("ui.GameLibraryPane.rename_installation_folder")
            : qcodex::desktop::ui_message("message.library-controller.remove_installation_registration");
        message_text = title;
        const auto notice =
            operation != Operation::load && operation != Operation::select && operation != Operation::restore
            ? application::Notification::CreateProgress(title.value())
            : nullptr;
        struct Delivery {
            std::mutex mutex;
            source::LibraryProgress latest;
            bool queued = false, finished = false;
        };
        const auto delivery = std::make_shared<Delivery>();
        const auto progress = [notice, delivery, dispatch = gui_dispatcher(this), this](
                                  const source::LibraryProgress &value) {
            report_notification(notice,
                {value.stage,
                    stage(value),
                    "files",
                    value.completed,
                    value.total ? std::optional(value.total) : std::nullopt});
            {
                const std::lock_guard lock(delivery->mutex);
                delivery->latest = value;
                if (delivery->queued || delivery->finished) {
                    return;
                }
                delivery->queued = true;
            }
            dispatch([this, delivery] {
                source::LibraryProgress value;
                {
                    const std::lock_guard lock(delivery->mutex);
                    delivery->queued = false;
                    if (delivery->finished) {
                        return;
                    }
                    value = delivery->latest;
                }
                message_text = text(stage(value));
                current_progress = value.total ? std::min(1., double(value.completed) / double(value.total)) : -1.;
                emit changed();
            }, [](diagnostics::Failure) {
            });
        };
        const auto previous = active_installation;
        const auto history_id = id;
        const auto history_path = path;
        const auto task = this->executor.launch(jobs::Lane::io,
            "background",
            [progress,
                service = &this->service,
                memory = &this->memory,
                previous,
                operation,
                id = std::move(id),
                path = std::move(path),
                name = std::move(name)](jobs::TaskContext &context) -> tasks::Result<application::SourceUpdateResult> {
            application::SourceUpdate request;
            request.id = id;
            request.name = name;
            request.path = path;
            request.previous = previous;
            switch (operation) {
            case Operation::restore:
                request.action = application::SourceAction::restore;
                break;
            case Operation::load:
                request.action = application::SourceAction::load;
                break;
            case Operation::add:
                request.action = application::SourceAction::add;
                break;
            case Operation::select:
                request.action = application::SourceAction::select;
                break;
            case Operation::update:
                request.action = application::SourceAction::update;
                break;
            case Operation::relocate:
                request.action = application::SourceAction::relocate;
                break;
            case Operation::rename:
                request.action = application::SourceAction::rename;
                break;
            case Operation::remove:
                request.action = application::SourceAction::remove;
                break;
            }
            return application::update_source(*service, *memory, request, context.stop_token(), progress);
        },
            jobs::Priority::foreground,
            [](const tasks::Result<application::SourceUpdateResult> &value) -> std::optional<diagnostics::Failure> {
            return value.value().committed ? std::nullopt : value.value().failure;
        });
        current = task.view();
        this->jobs.push_back(current);
        observe_job(notice, task.view());
        consume_gui(task,
            this,
            [this, operation, notice, delivery, history_id, history_path, control = task.view()](
                tasks::Result<application::SourceUpdateResult> result) {
            {
                const std::lock_guard lock(delivery->mutex);
                delivery->finished = true;
            }
            is_busy = false;
            current_progress = -1;
            const auto outcome = control.outcome();
            if (!result) {
                complete_notification(notice, task_failure(result.error()));
                message_text = text(result.error().message);
                this->error = text(result.error().code);
                emit changed();
                return;
            }
            const auto &state = result.value();
            const auto operation_failure = state.failure ? state.failure : state.refresh_failure;
            complete_notification(notice,
                operation_failure ? task_failure(*operation_failure) : jobs::Outcome{jobs::State::succeeded, {}});
            if (state.failure) {
                message_text = failure(state.failure, this->error);
                if (state.committed) {
                    message_text = ui_message("message.library-controller.changes_saved", {message_text});
                }
            } else {
                this->error.clear();
                message_text = operation == Operation::add
                    ? ui_message(
                          "message.library-controller.installation_folder_registered_all_assets_are_available_to_browse")
                    : operation == Operation::select ? ui_message("message.library-controller.asset_source_selected")
                    : operation == Operation::update || operation == Operation::relocate
                    ? ui_message(state.changed ? "message.library-controller.asset_source_registration_updated"
                                               : "message.library-controller.asset_source_registration_unchanged")
                    : operation == Operation::rename
                    ? ui_message("message.library-controller.installation_folder_renamed")
                    : operation == Operation::remove
                    ? ui_message(
                          "message.library-controller.registration_archived_the_original_game_files_and_shared_catalog_cache_are_preserved")
                    : ui_message("message.library-controller.resource_library_loaded");
            }
            if (state.refresh_failure) {
                QString code;
                message_text += ui_message("message.library-controller.could_not_read_resource_library",
                    {failure(state.refresh_failure, code)});
            }
            if (state.ready) {
                rows.clear();
                this->selected = state.snapshot.selected ? text(*state.snapshot.selected) : QString{};
                for (const auto &folder : state.snapshot.folders) {
                    bool selected = this->selected == text(folder.id);
                    for (const auto &record : state.snapshot.games) {
                        if (record.folder_id == folder.id && this->selected == text(record.id)) {
                            selected = true;
                        }
                    }
                    UiText diagnostics;
                    for (std::size_t n = 0; n < (std::min)(folder.diagnostics.size(), std::size_t{20}); ++n) {
                        const auto &d = folder.diagnostics[n];
                        if (n) {
                            diagnostics += "\n";
                        }
                        diagnostics += QString::fromStdWString(d.path.lexically_relative(folder.root).native()) + ": " +
                            text(d.code) + " — " + text(d.message);
                    }
                    rows.push_back(QVariantMap{{"id", text(folder.id)},
                        {"name", text(folder.display_name)},
                        {"root", QString::fromStdWString(folder.root.native())},
                        {"selected", selected},
                        {"diagnosticCount", qulonglong(folder.diagnostics.size())},
                        {"diagnostics", diagnostics}});
                }
                emit libraryChanged();
            }
            if (state.activate && (state.committed || (state.ready && outcome.state != jobs::State::cancelled))) {
                active_installation = state.active;
                if (active_installation && !state.failure) {
                    const auto folder = std::ranges::find(
                        state.snapshot.folders, active_installation->folder_id, &source::InstallationFolder::id);
                    if (folder != state.snapshot.folders.end()) {
                        preferences.remember_source(folder->id, folder->root);
                    }
                }
                if (suppress_activation) {
                    pending_activation = true;
                } else {
                    emit installationChanged(active_installation && active_installation->indexed_only);
                }
            }
            if (operation == Operation::remove && state.committed) {
                preferences.forget_source(history_id);
            }
            if ((operation == Operation::add || operation == Operation::relocate) && state.committed &&
                !state.failure) {
                preferences.remember_browse(history_path);
            }
            emit changed();
        });
        emit changed();
    }
}
