#include <qcodex/application/names.hpp>
#include "tasks/outcome.hpp"
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "dictionary_controller.hpp"
#include "source_display_name.hpp"
#include "saluki_package.hpp"
#include "preview/installation_identity.hpp"
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include "tasks/transfer_tasks.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <QVariantMap>
#include <algorithm>
#include <charconv>
#include <format>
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
        QString text(const std::string &s) {
            return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
        }
        localization::Text stage(const names::Progress &value) {
            const auto label = value.stage == "check"
                ? localization::message("message.dictionary-controller.inspect_dictionary")
                : value.stage == "fingerprint"
                ? localization::message("message.dictionary-controller.fingerprint_word_lists")
                : value.stage == "download" ? localization::message("message.dictionary-controller.download_word_lists")
                : value.stage == "parse"    ? localization::message("message.dictionary-controller.read_word_lists")
                : (value.stage == "compare" || value.stage == "compare_manifest")
                ? localization::message("message.dictionary-controller.compare_word_lists")
                : value.stage == "write_wait"
                ? localization::message("message.dictionary-controller.wait_for_dictionary_writer")
                : value.stage == "write"
                ? localization::message("message.dictionary-controller.write_dictionary_entries")
                : value.stage == "search"
                ? localization::message("message.dictionary-controller.update_dictionary_search")
                : value.stage == "commit" ? localization::message("message.dictionary-controller.commit_dictionary")
                : value.stage == "refresh"
                ? localization::message("message.dictionary-controller.refresh_dictionary_page")
                : localization::message("message.dictionary-controller.prepare_dictionary");
            return localization::Text(label) + (value.current.empty() ? "" : " · " + value.current);
        }
        UiText failure(const std::optional<diagnostics::Failure> &failure, QString &code) {
            if (!failure) {
                return {};
            }
            code = QString::fromStdString(failure->code);
            return task_error(failure);
        }
    } // namespace
    struct DictionaryController::State {
        std::optional<names::Browse> result;
        std::optional<names::ChoiceUpdate> choice;
        std::optional<names::ImportReport> imported;
        names::Key choice_key = 0;
        std::string choice_name;
        std::optional<diagnostics::Failure> error;
        bool choice_manual = true, committed = false, exported = false;
        std::uint64_t exported_rows = 0;
        std::filesystem::path export_path;
        QString export_game;
    };
    DictionaryController::DictionaryController(
        const names::DictionaryService &service, const catalog::Service &catalog, jobs::Executor &jobs, QObject *parent)
        : QAbstractListModel(parent), service(service), catalog(catalog), executor(jobs) {
        names_debounce.setSingleShot(true);
        names_debounce.setInterval(0);
        connect(&names_debounce, &QTimer::timeout, this, [this] {
            if (!closing) {
                emit dictionaryChanged();
            }
        });
        dictionary_connection = service.changed().Subscribe([this] {
            QMetaObject::invokeMethod(this, [this] {
                if (!closing) {
                    names_debounce.start();
                }
            }, Qt::QueuedConnection);
        });
        this->query.limit = 100;
        this->query.filter = "conflicts";
        debounce.setSingleShot(true);
        debounce.setInterval(200);
        connect(&debounce, &QTimer::timeout, this, [this] {
            if (!is_busy && !closing) {
                run(Operation::load);
            }
        });
    }
    DictionaryController::~DictionaryController() {
        dictionary_connection.Disconnect();
        closing = true;
        cancel();
        candidate_task.cancel();
        for (const auto &job : this->jobs) {
            job.wait();
        }
    }
    void DictionaryController::set_installation(std::optional<source::SourceContext> value, QString name) {
        if ((!value && !this->installation) ||
            (value && this->installation && same_preview_installation(*value, *this->installation) &&
                name == this->installation_name)) {
            return;
        }
        this->installation = std::move(value);
        this->installation_name = this->installation ? std::move(name) : QString{};
        emit changed();
    }
    QUrl DictionaryController::missing_export_default() const {
        return QUrl::fromLocalFile(QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                .filePath(QStringLiteral("missing-names.csv")));
    }
    void DictionaryController::exportMissing(const QUrl &file) {
        if (busy() || closing) {
            return;
        }
        if (!this->installation) {
            this->error = "installation_required";
            message_text =
                qcodex::desktop::ui_message("message.dictionary-controller.select_or_identify_an_asset_source_first");
            emit changed();
            return;
        }
        if (!file.isLocalFile() || file.toLocalFile().isEmpty()) {
            this->error = "invalid_path";
            message_text = qcodex::desktop::ui_message("message.dictionary-controller.select_a_new_local_csv_file");
            emit changed();
            return;
        }
        run(Operation::export_missing, {}, {}, std::filesystem::path(file.toLocalFile().toStdWString()));
    }
    QString DictionaryController::selected_hash() const {
        return this->selected ? text(std::format("{:016x}", *this->selected)) : QString{};
    }
    QHash<int, QByteArray> DictionaryController::roleNames() const {
        return {{RowDataRole, "rowData"}};
    }
    QVariant DictionaryController::data(const QModelIndex &item, int role) const {
        if (!item.isValid() || item.column() != 0 || item.row() < 0 || item.row() >= rowCount() ||
            role != RowDataRole) {
            return {};
        }
        const auto &row = row_data[item.row()];
        return QVariantMap{{"hash", text(std::format("{:016x}", row.key))},
            {"name", text(row.selected.name)},
            {"defaultName", text(row.selected.default_name)},
            {"candidates", QVariant::fromValue<qulonglong>(row.selected.candidates)},
            {"manual", row.selected.manual}};
    }
    void DictionaryController::cancelCandidates() {
        ++candidate_epoch;
        candidate_task.cancel();
        if (is_loading_candidates) {
            is_loading_candidates = false;
            emit changed();
        }
    }
    void DictionaryController::clear_candidates() {
        cancelCandidates();
        this->selected.reset();
        selected_name_text.clear();
        candidate_rows.clear();
        candidate_error_text.clear();
        is_manual = false;
        emit dataChanged();
        emit changed();
    }
    void DictionaryController::request_reload(bool immediate) {
        ++this->epoch;
        clear_candidates();
        pending = true;
        if (is_busy && !mutation) {
            this->current.cancel();
        }
        if (!is_busy && !closing) {
            if (immediate) {
                run(Operation::load);
            } else {
                debounce.start();
            }
        }
        emit changed();
    }
    void DictionaryController::reload() {
        this->query.cursor.reset();
        history.clear();
        next.reset();
        paging_ready = true;
        request_reload(true);
    }
    void DictionaryController::search(const QString &value, const QString &filter) {
        const auto words = value.toStdString(), kind = filter.toStdString();
        if (this->query.text == words && this->query.filter == kind) {
            return;
        }
        this->query.text = words;
        this->query.filter = kind;
        this->query.cursor.reset();
        history.clear();
        next.reset();
        paging_ready = true;
        request_reload();
    }
    void DictionaryController::nextPage() {
        if (is_busy || !has_next()) {
            return;
        }
        history.push_back(this->query.cursor);
        this->query.cursor = next;
        this->selected.reset();
        ++this->epoch;
        run(Operation::load);
    }
    void DictionaryController::previousPage() {
        if (is_busy || !has_previous()) {
            return;
        }
        this->query.cursor = history.back();
        history.pop_back();
        this->selected.reset();
        ++this->epoch;
        run(Operation::load);
    }
    void DictionaryController::inspect(const QString &value) {
        if (busy() || closing) {
            return;
        }
        const auto hash = value.toStdString();
        names::Key key = 0;
        const auto parsed = std::from_chars(hash.data(), hash.data() + hash.size(), key, 16);
        if (hash.size() != 16 || parsed.ec != std::errc{} || parsed.ptr != hash.data() + hash.size() ||
            key > INT64_MAX) {
            return;
        }
        cancelCandidates();
        this->selected = key;
        selected_name_text.clear();
        candidate_rows.clear();
        is_manual = false;
        candidate_error_text.clear();
        is_loading_candidates = true;
        const auto epoch = candidate_epoch;
        const auto expected = this->identity;
        emit dataChanged();
        emit changed();
        std::erase_if(this->jobs, [](const auto &job) {
            return job.ready();
        });
        const auto task = executor.launch(jobs::Lane::io,
            "background",
            [service = &this->service, key, expected, domain = this->query.domain](
                jobs::TaskContext &context) -> tasks::Result<names::CandidateView> {
            qcodex::names::CandidateView result;
            if (diagnostics::Failure result_failure;
                !service->inspect(key, result, result_failure, context.stop_token(), domain)) {
                return result_failure;
            }
            if (result.identity != expected || !result.selection) {
                return diagnostics::Failure{"dictionary_changed",
                    localization::message(
                        "message.dictionary-controller.the_dictionary_or_mapping_changed_reload_the_local_dictionary")};
            }
            return result;
        });
        candidate_task = task.view();
        this->jobs.push_back(candidate_task);
        consume_gui(task, this, [this, key, expected, epoch](tasks::Result<names::CandidateView> result) {
            if (closing || epoch != candidate_epoch || this->selected != key || this->identity != expected) {
                return;
            }
            is_loading_candidates = false;
            if (!result) {
                candidate_error_text = text(result.error().message);
            } else {
                const auto &value = result.value();
                for (const auto &name : value.candidates) {
                    candidate_rows.push_back(text(name));
                }
                selected_name_text = text(value.selection->name);
                is_manual = value.selection->manual;
            }
            emit dataChanged();
            emit changed();
        });
    }
    void DictionaryController::selectSource(const QString &id) {
        if (busy() || closing || id == this->active) {
            return;
        }
        run(Operation::select, id.toStdString());
    }
    void DictionaryController::addSource(const QString &repository, const QString &branch) {
        if (is_busy || closing) {
            return;
        }
        this->selected.reset();
        run(Operation::add, repository.toStdString(), branch.toStdString());
    }
    void DictionaryController::synchronize() {
        run(Operation::sync, {}, {});
    }
    void DictionaryController::importCsv(const QUrl &path, const QString &commit) {
        if (!path.isLocalFile() || path.toLocalFile().isEmpty()) {
            this->error = "invalid_path";
            message_text = qcodex::desktop::ui_message("message.dictionary-controller.select_a_local_csv_directory");
            emit changed();
            return;
        }
        run(Operation::import_csv, commit.toStdString(), {}, std::filesystem::path(path.toLocalFile().toStdWString()));
    }
    void DictionaryController::importSaluki(const QUrl &path) {
        if (path.isLocalFile() && !path.toLocalFile().isEmpty()) {
            run(Operation::import_saluki, {}, {}, std::filesystem::path(path.toLocalFile().toStdWString()));
        }
    }
    void DictionaryController::choose(const QString &value) {
        if (this->selected && !is_loading_candidates && candidate_error_text.isEmpty() &&
            candidate_rows.contains(value) && value != selected_name_text) {
            run(Operation::choose, value.toStdString());
        }
    }
    void DictionaryController::restoreDefault() {
        if (this->selected && is_manual && !is_loading_candidates) {
            const auto row = std::ranges::find(row_data, *this->selected, &names::Row::key);
            if (row != row_data.end()) {
                run(Operation::restore, row->selected.default_name);
            }
        }
    }
    void DictionaryController::cancel() {
        if (!is_busy) {
            return;
        }
        this->current.cancel();
    }
    void DictionaryController::prepareClose() {
        closing = true;
        pending = false;
        debounce.stop();
        ++this->epoch;
        cancel();
        cancelCandidates();
    }
    void DictionaryController::resume() {
        closing = false;
        reload();
    }
    void DictionaryController::publish(const names::Browse &value) {
        dictionary_sources.clear();
        for (const auto &item : value.sources.items) {
            dictionary_sources.push_back(QVariantMap{{"id", text(item.id)},
                {"title", dictionary_source_label(item.source.repository) + " @ " + text(item.source.branch)},
                {"localSaluki", text(item.source.repository).compare(QString::fromLatin1(names::saluki_repository),
                                      Qt::CaseInsensitive) == 0 &&
                        item.source.branch == names::saluki_branch}});
        }
        this->active = text(value.sources.active);
        publish_status(value.status);
        beginResetModel();
        row_data = value.page.rows;
        endResetModel();
        next = value.page.next_cursor;
        paging_ready = true;
        is_loaded = true;
        emit dataChanged();
    }
    void DictionaryController::publish_status(const names::Status &status) {
        this->identity = status.identity;
        is_acquired = !status.commit.empty() || status.keys != 0;
        summary_text = qcodex::desktop::ui_message(
            "message.dictionary-controller.keys_mappings_conflicts_manual_selections_commit",
            {status.keys,
                status.mappings,
                status.conflicts,
                status.manual,
                status.commit.empty() ? qcodex::desktop::ui_message("message.dictionary-controller.not_downloaded")
                                      : text(status.commit)});
    }
    void DictionaryController::publish_choice(
        const names::ChoiceUpdate &value, names::Key key, std::string_view fallback, bool manual) {
        if (value.status) {
            publish_status(*value.status);
        }
        if (const auto row = std::ranges::find(row_data, key, &names::Row::key); row != row_data.end()) {
            if (value.selection) {
                row->selected = *value.selection;
            } else {
                row->selected.name = fallback;
                row->selected.manual = manual;
            }
            const auto at = index(static_cast<int>(row - row_data.begin()));
            if (this->query.filter == "manual" && !row->selected.manual) {
                beginRemoveRows({}, at.row(), at.row());
                row_data.erase(row);
                endRemoveRows();
            } else {
                emit QAbstractItemModel::dataChanged(at, at, {RowDataRole});
            }
        }
        selected_name_text = value.selection ? text(value.selection->name) : text(fallback);
        is_manual = value.selection ? value.selection->manual : manual;
        // 选择提交使原游标失效；前端清空历史，成功刷新后由首页返回新游标。
        history.clear();
        this->query.cursor.reset();
        next.reset();
        paging_ready = false;
        emit dataChanged();
    }
    void DictionaryController::run(
        Operation operation, std::string first, std::string second, std::filesystem::path path) {
        if (is_busy || closing) {
            return;
        }
        debounce.stop();
        pending = false;
        std::erase_if(this->jobs, [](const auto &job) {
            return job.ready();
        });
        mutation = operation != Operation::load;
        const bool choosing = operation == Operation::choose || operation == Operation::restore;
        if (choosing) {
            cancelCandidates();
        } else {
            clear_candidates();
        }
        if (mutation && operation != Operation::export_missing) {
            if (!choosing && operation != Operation::sync && operation != Operation::import_csv) {
                this->query.cursor.reset();
                history.clear();
                next.reset();
                paging_ready = true;
            }
            ++this->epoch;
        }
        const auto epoch = this->epoch;
        const auto query = this->query;
        const auto selection = this->selected;
        const auto expected = this->identity;
        const auto installation = this->installation;
        const auto installation_name = this->installation_name;
        is_busy = true;
        this->error.clear();
        message_text = operation == Operation::export_missing
            ? qcodex::desktop::ui_message("message.dictionary-controller.exporting_missing_names", {installation_name})
            : mutation ? qcodex::desktop::ui_message("message.dictionary-controller.updating_dictionary")
                       : qcodex::desktop::ui_message("ui.NameDictionaryPane.reading_name_dictionary");
        emit changed();
        const auto progress_notice =
            mutation ? application::Notification::CreateProgress(message_text.value()) : nullptr;
        const auto task = executor.launch(operation == Operation::sync ? jobs::Lane::resource : jobs::Lane::io,
            "background",
            [progress_notice,
                service = &this->service,
                catalog = &this->catalog,
                operation,
                query,
                selection,
                expected,
                installation,
                installation_name,
                first = std::move(first),
                second = std::move(second),
                path = std::move(path)](jobs::TaskContext &context) -> tasks::Result<std::shared_ptr<State>> {
            auto state = std::make_shared<State>();
            const auto stop = context.stop_token();
            const auto progress = [progress_notice](const names::Progress &value) {
                report_notification(progress_notice,
                    {value.stage,
                        stage(value),
                        value.total ? "files" : "",
                        value.completed,
                        value.total ? std::optional(value.total) : std::nullopt});
            };
            const auto run = [&](diagnostics::Failure &prepare_failure) -> bool {
                if (operation == Operation::export_missing) {
                    if (!installation) {
                        prepare_failure = diagnostics::Failure{"installation_required",
                            localization::message(
                                "message.dictionary-controller.missing_name_export_has_no_captured_installation")};
                        return false;
                    }
                    report_notification(progress_notice,
                        {"export",
                            localization::message(
                                "message.dictionary-controller.reading_catalog_and_name_snapshots_and_generating_csv"),
                            "rows"});
                    std::uint64_t rows;
                    if (!catalog->export_missing_names(*installation, path, rows, prepare_failure, stop)) {
                        return false;
                    }
                    report_notification(progress_notice, {"export", {}, "rows", rows, rows});
                    state->exported_rows = rows;
                    state->committed = state->exported = true;
                    state->export_path = path;
                    state->export_game = installation_name;
                    return true;
                }
                if (operation == Operation::import_saluki) {
                    names::Sources before;
                    if (!service->sources(before, prepare_failure, stop)) {
                        return false;
                    }
                    const auto is_saluki = [](const names::SourceEntry &entry) {
                        return text(entry.source.repository).compare(QString::fromLatin1(names::saluki_repository),
                                   Qt::CaseInsensitive) == 0 &&
                            entry.source.branch == names::saluki_branch;
                    };
                    const auto existing = std::ranges::find_if(before.items, is_saluki);
                    if (existing != before.items.end()) {
                        prepare_failure = {"saluki_exists",
                            localization::message("ui.NameDictionaryPane.saluki_already_exists")};
                        return false;
                    }
                    QTemporaryDir csv;
                    std::string revision;
                    if (!csv.isValid()) {
                        prepare_failure = {"saluki_staging_failed",
                            localization::message("message.dictionary-controller.saluki_staging_failed")};
                        return false;
                    }
                    report_notification(progress_notice,
                        {"saluki", localization::message("ui.NameDictionaryPane.import_saluki")});
                    if (!prepare_saluki_csv(QString::fromStdWString(path.wstring()), csv.path(), revision,
                            prepare_failure, stop)) {
                        return false;
                    }
                    auto added = service->add_source(names::saluki_repository, names::saluki_branch, stop, {}, true);
                    if (added.failure) {
                        prepare_failure = added.failure->code == "name_source_exists"
                            ? diagnostics::Failure{"saluki_exists",
                                  localization::message("ui.NameDictionaryPane.saluki_already_exists")}
                            : *added.failure;
                        return false;
                    }
                    const auto item = std::ranges::find_if(added.sources->items, is_saluki);
                    if (item == added.sources->items.end()) {
                        prepare_failure = {"saluki_source_missing",
                            localization::message("message.dictionary-controller.saluki_source_missing")};
                        return false;
                    }
                    const auto source_id = item->id;
                    auto report = service->import_csv(
                        std::filesystem::path(csv.path().toStdWString()), revision, stop, progress, source_id);
                    if (report.failure && !report.committed) {
                        prepare_failure = *report.failure;
                        if (!before.active.empty()) {
                            service->select_source(before.active);
                        }
                        const auto removed = service->remove_source(source_id);
                        if (removed.failure) {
                            prepare_failure = *removed.failure;
                        }
                        return false;
                    }
                    state->committed = report.committed;
                    state->error = report.failure;
                    state->imported = std::move(report);
                    names::Browse refreshed;
                    auto refreshed_query = query;
                    refreshed_query.cursor.reset();
                    if (diagnostics::Failure refresh_failure; service->browse(refreshed_query, refreshed, refresh_failure)) {
                        state->result = std::move(refreshed);
                    } else if (!state->error) {
                        state->error = std::move(refresh_failure);
                    }
                    return true;
                }
                application::DictionaryRequest request;
                application::DictionaryView view;
                view.query = query;
                request.query = query;
                if (operation == Operation::choose || operation == Operation::restore) {
                    request.operation = application::DictionaryOperation::choose;
                    request.keys = {*selection};
                    request.choice = operation == Operation::restore ? std::nullopt : std::optional(first);
                    view.expected = expected;
                } else if (operation == Operation::select) {
                    request.operation = application::DictionaryOperation::select_source;
                    request.source_id = first;
                } else if (operation == Operation::add) {
                    request.operation = application::DictionaryOperation::add_source;
                    request.repository = first;
                    request.branch = second;

                } else if (operation == Operation::sync) {
                    request.operation = application::DictionaryOperation::sync;

                } else if (operation == Operation::import_csv) {
                    request.operation = application::DictionaryOperation::import_csv;
                    request.directory = path;
                    request.commit = first;
                }
                auto value = application::dictionary(*service, request, stop, progress, view);
                state->committed = value.committed;
                state->imported = std::move(value.imported);
                state->choice = std::move(value.choice);
                state->result = std::move(value.browse);
                if (state->choice) {
                    state->choice_key = *selection;
                    state->choice_name = first;
                    state->choice_manual = operation != Operation::restore;
                }
                state->error = value.failure ? value.failure : value.refresh_failure;
                if (value.failure && !value.committed) {
                    prepare_failure = *value.failure;
                    return false;
                }
                return true;
            };
            if (diagnostics::Failure run_failure; !run(run_failure)) {
                return run_failure;
            }
            return state;
        });
        this->current = task.view();
        this->jobs.push_back(this->current);
        observe_job(progress_notice, task.view());
        if (progress_notice) {
            progress_updates = std::make_unique<NotificationUpdates>(this, [this, progress_notice](const auto &) {
                if (!this->current.valid()) {
                    return;
                }
                const auto value = progress_notice->Snapshot();
                if (value.progress.stage_id.empty()) {
                    return;
                }
                message_text = text(value.progress.detail);
                if (value.progress.total) {
                    message_text += QStringLiteral(" (%1/%2)").arg(value.progress.completed).arg(*value.progress.total);
                }
                emit changed();
            }, progress_notice->Snapshot().id);
        }
        consume_gui(task,
            this,
            [this, epoch, operation, progress_notice, control = task.view()](
                tasks::Result<std::shared_ptr<State>> result) {
            const auto outcome = control.outcome();
            auto state = result ? std::move(result).value() : std::make_shared<State>();
            if (!result) {
                state->error = result.error();
            }
            complete_notification(progress_notice,
                state->error ? task_failure(*state->error) : jobs::Outcome{jobs::State::succeeded, {}});
            progress_updates.reset();
            is_busy = false;
            mutation = false;
            if (state->error) {
                message_text = failure(state->error, this->error);
                if (state->committed) {
                    message_text =
                        qcodex::desktop::ui_message("message.library-controller.changes_saved", {message_text});
                }
            } else if (state->exported) {
                this->error.clear();
                message_text = qcodex::desktop::ui_message("message.dictionary-controller.exported_missing_names",
                    {qulonglong(state->exported_rows),
                        state->export_game,
                        QString::fromStdWString(state->export_path.wstring())});
            } else if (state->choice) {
                this->error.clear();
                message_text = state->choice_manual
                    ? qcodex::desktop::ui_message("message.dictionary-controller.name_saved")
                    : qcodex::desktop::ui_message("message.dictionary-controller.default_name_restored");
            } else if (state->imported) {
                this->error.clear();
                const auto &report = *state->imported;
                message_text = operation == Operation::import_saluki
                    ? qcodex::desktop::ui_message("ui.NameDictionaryPane.saluki_imported")
                    : report.changed_files
                    ? qcodex::desktop::ui_message(
                          "message.dictionary-controller.updated_word_lists", {report.changed_files})
                    : operation == Operation::sync
                    ? qcodex::desktop::ui_message("message.dictionary-controller.already_up_to_date")
                    : qcodex::desktop::ui_message("message.dictionary-controller.word_lists_unchanged");
                if (report.discarded_choices) {
                    message_text += qcodex::desktop::ui_message(
                        "message.dictionary-controller.removed_invalid_manual_selections", {report.discarded_choices});
                }
            } else if (state->result) {
                this->error.clear();
                message_text = operation == Operation::add
                    ? qcodex::desktop::ui_message("message.dictionary-controller.github_source_added")
                    : operation == Operation::select
                    ? qcodex::desktop::ui_message("message.dictionary-controller.dictionary_source_switched")
                    : qcodex::desktop::ui_message("message.dictionary-controller.local_dictionary_loaded");
            } else if (outcome.state == jobs::State::cancelled) {
                this->error = "cancelled";
                message_text = qcodex::desktop::ui_message("message.dictionary-controller.operation_cancelled");
            } else {
                message_text = failure(outcome.failure, this->error);
            }
            if (!closing && epoch == this->epoch) {
                if (state->imported && state->imported->content_changed) {
                    history.clear();
                    this->query.cursor.reset();
                    next.reset();
                    paging_ready = false;
                }
                if (state->choice) {
                    publish_choice(*state->choice, state->choice_key, state->choice_name, state->choice_manual);
                }
                if (state->result) {
                    publish(*state->result);
                }
                if (state->choice && state->committed) {
                    clear_candidates();
                }
            }
            if (!closing && state->committed && this->error.isEmpty()) {
                emit notice(state->exported
                        ? qcodex::desktop::ui_message("message.dictionary-controller.missing_hashes_exported")
                        : message_text);
            }
            emit changed();
            if (pending && !closing) {
                debounce.start();
            }
        });
    }
} // namespace qcodex::desktop
