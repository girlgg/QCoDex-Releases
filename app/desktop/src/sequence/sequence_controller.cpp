#include <qcodex/application/sequences.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "sequence_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <QMetaObject>
#include <QTimer>
#include <numbers>
#include <qcodex/sequences/editing.hpp>
#include <tuple>
#include <utility>

namespace qcodex::desktop {
    namespace {
        UiText failure(const jobs::Outcome &outcome) {
            return task_error(
                outcome, qcodex::desktop::ui_message("message.sequence-controller.project_operation_failed"));
        }
        std::uint64_t id(const QString &value) {
            bool ok = false;
            const auto result = value.toULongLong(&ok);
            return ok ? result : 0;
        }
        QVariantMap row(const sequence::Object &object) {
            const auto *native = std::get_if<sequence::ModelSource>(&object.source);
            const auto *character = std::get_if<composition::CharacterSelection>(&object.source);
            QVariantMap value{{"id", QString::number(object.id)},
                {"label", QString::fromStdString(object.label)},
                {"asset", native ? QString::fromStdString(native->asset_id) : QString{}},
                {"sourceKind",
                    native          ? QStringLiteral("model")
                        : character ? QStringLiteral("character")
                        : std::holds_alternative<composition::WeaponSelection>(object.source)
                        ? QStringLiteral("weapon")
                        : QStringLiteral("weapon_configuration")},
                {"skin", character ? QString::fromStdString(character->skin_identity) : QString{}},
                {"lod",
                    std::visit(
                        [](const auto &source) -> std::uint32_t {
                if constexpr (requires { source.lod; }) {
                    return source.lod;
                } else {
                    return 0;
                }
            }, object.source)},
                {"x", object.transform.translation[0]},
                {"y", object.transform.translation[1]},
                {"z", object.transform.translation[2]},
                {"yaw",
                    2 * std::atan2(object.transform.rotation[2], object.transform.rotation[3]) * 180 /
                        std::numbers::pi_v<float>},
                {"parent", object.mount ? QString::number(object.mount->parent) : QString{}},
                {"scope", object.mount ? QString::fromStdString(object.mount->scope) : QString{}},
                {"bone", object.mount ? QString::fromStdString(object.mount->bone) : QString{}}};
            return value;
        }
        QVariantMap track_row(const sequence::Track &track) {
            QVariantMap result{{"id", QString::number(track.id)},
                {"object", QString::number(track.object)},
                {"parent", QString::number(track.parent)},
                {"label", QString::fromStdString(track.label)},
                {"mode",
                    track.mode == asset::AnimPlaybackMode::additive             ? 0
                        : track.mode == asset::AnimPlaybackMode::lerp_to_target ? 1
                                                                                : 2},
                {"weight", track.weight},
                {"muted", track.muted},
                {"hasMask", track.bone_mask.has_value()}};
            if (track.blend_input) {
                result["blendInput"] = *track.blend_input;
            }
            if (track.blend_position) {
                result["blendPosition"] = *track.blend_position;
            }
            return result;
        }
        QVariantMap row(const sequence::Clip &clip) {
            QVariantList keys;
            for (const auto &key : clip.weight_keys) {
                keys.push_back(QVariantMap{{"time", key.time}, {"value", key.value}});
            }
            QStringList mask;
            if (clip.bone_mask) {
                for (const auto &bone : *clip.bone_mask) {
                    mask.push_back(QString::fromStdString(bone));
                }
            }
            QVariantMap event_weight;
            if (clip.event_weight) {
                QStringList markers;
                for (const auto &marker : clip.event_weight->markers) {
                    markers.push_back(QString::fromStdString(marker));
                }
                event_weight = {{"sourceClip", QString::number(clip.event_weight->source_clip)}, {"markers", markers}};
            }
            QVariantMap event_sample;
            if (clip.event_sample) {
                const auto &sample = *clip.event_sample;
                event_sample = {{"sourceClip", QString::number(sample.source_clip)},
                    {"marker", QString::fromStdString(sample.marker)},
                    {"before", sample.phases[0]}, {"after", sample.phases[1]}};
            }
            return {{"id", QString::number(clip.id)},
                {"object", QString::number(clip.object)},
                {"track", QString::number(clip.track)},
                {"label", QString::fromStdString(clip.label)},
                {"asset", QString::fromStdString(clip.animation)},
                {"scope", QString::fromStdString(clip.scope)},
                {"start", clip.start},
                {"duration", clip.duration},
                {"sourceIn", clip.source_in},
                {"speed", clip.speed},
                {"weight", clip.weight},
                {"mode",
                    clip.mode == asset::AnimPlaybackMode::additive             ? 0
                        : clip.mode == asset::AnimPlaybackMode::lerp_to_target ? 1
                                                                               : 2},
                {"looping", clip.looping},
                {"muted", clip.muted},
                {"solo", clip.solo},
                {"keys", keys},
                {"eventWeight", event_weight},
                {"eventSample", event_sample},
                {"hasMask", clip.bone_mask.has_value()},
                {"mask", mask}};
        }

    } // namespace
    SequenceController::SequenceController(const sequence::Library &library,
        const sources::Library &games,
        const catalog::Service &catalog,
        const preview::Service &previews,
        jobs::Executor &jobs,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        std::shared_ptr<const materials::Compiler> compiler,
        QObject *parent)
        : QObject(parent), library(library), games(games), catalog(catalog), jobs(jobs), characters(characters),
          weapons(weapons), mount_bone_rows(this), mask_bone_rows(this),
          playback_controller(games, catalog, previews, jobs, characters, weapons, std::move(compiler), this) {
        connect(&playback_controller, &SequencePlaybackController::timeChanged, this, [this] {
            current_time = float(playback_controller.time());
            emit viewChanged();
        });
        connect(&playback_controller, &SequencePlaybackController::rigChanged, this, &SequenceController::refresh_rig);
        connect(playback_controller.preview(),
            &GeometryPreview::namesChanged,
            this,
            &SequenceController::refresh_rig_names);
        connect(this, &SequenceController::selectionChanged, this, &SequenceController::refresh_rig);
        connect(this, &SequenceController::projectChanged, this, &SequenceController::refresh_rig);
        connect(this, &SequenceController::rigChanged, this, &SequenceController::refresh_animation_targets);
        connect(&playback_controller, &SequencePlaybackController::changed, this, &SequenceController::clipInfoChanged);
        connect(&playback_controller, &SequencePlaybackController::changed, this, [this] {
            if (!playback_controller.busy() && !additions.empty()) {
                schedule_additions();
            }
        });
        connect(this, &SequenceController::selectionChanged, this, &SequenceController::clipInfoChanged);
        connect(this, &SequenceController::selectionChanged, this, &SequenceController::clipWeightChanged);
        connect(this, &SequenceController::viewChanged, this, &SequenceController::clipWeightChanged);
        refresh_rig();
    }
    SequenceController::~SequenceController() {
        clearAdditions();
        for (const auto &job : jobs_pending) {
            job.cancel();
        }
        for (const auto &job : jobs_pending) {
            job.wait();
        }
    }
    void SequenceController::set_registration(std::optional<source::Registration> value) {
        current = std::move(value);
        emit changed();
    }
    void SequenceController::task(UiText title,
        std::function<tasks::Result<void>(std::stop_token)> work,
        std::function<bool(diagnostics::Failure &)> accept,
        bool,
        std::shared_ptr<application::Notification> observation,
        jobs::Lane lane) {
        if (is_busy) {
            return;
        }
        is_busy = true;
        error_text.clear();
        status_text = title;
        std::erase_if(jobs_pending, [](const auto &job) {
            return job.ready();
        });
        if (!observation) {
            observation = application::Notification::CreateProgress((title).value());
        }
        this->observation = observation;
        qcodex::jobs::TaskHandle admitted_value;
        diagnostics::Failure admitted_failure;
        const bool admitted = this->jobs.launch(lane,
            [work = std::move(work), observation](std::stop_token stop) -> tasks::Result<void> {
            observation->SetStage(
                qcodex::localization::message("message.sequence-controller.processing_project_and_sources"));
            return work(stop);
        },
            admitted_value,
            admitted_failure,
            [this, accept = std::move(accept), observation, dispatch = gui_dispatcher(this)](
                const jobs::Outcome &outcome) {
            dispatch([this, accept, observation, outcome] {
                is_busy = false;
                auto terminal = outcome;
                const bool owned = std::exchange(creating_owned, false);
                UiText error;
                if (terminal.state == jobs::State::succeeded) {
                    if (diagnostics::Failure published_failure; !accept(published_failure)) {
                        error = ui_text(published_failure.message);
                        terminal = {jobs::State::failed, published_failure};
                    }
                } else if (terminal.state == jobs::State::cancelled) {
                    status_text =
                        qcodex::desktop::ui_message("message.sequence-controller.project_operation_cancelled");
                } else {
                    error = failure(terminal);
                }
                error_text = error;
                if (!error.isEmpty() || terminal.state == jobs::State::cancelled) {
                    continue_after_save = false;
                    pending = {};
                }
                if (!error.isEmpty()) {
                    complete_notification(observation, terminal, error);
                } else {
                    complete_notification(observation, terminal, {});
                }
                if (active_addition && active_addition->observation == observation) {
                    active_addition.reset();
                }
                if (owned && !edit.document()) {
                    clearAdditions();
                }
                emit changed();
                emit additionsChanged();
                if (close_pending) {
                    close_pending = false;
                    if (requestClose()) {
                        emit closeReady();
                    }
                    return;
                }
                schedule_additions();
                if (!is_busy && additions.empty() && library_refresh_pending) {
                    update_library();
                }
            }, [](diagnostics::Failure) {
            });
        });
        if (admitted) {
            current_task = std::move(admitted_value);
            jobs_pending.push_back(current_task);
            observe_job(observation, current_task);
            bind_notification_cancel(observation, [this, job = current_task, observation] {
                job.cancel();
                if (this->observation == observation) {
                    cancel();
                }
            });
        } else {
            is_busy = false;
            const bool owned = std::exchange(creating_owned, false);
            active_addition.reset();
            if (owned) {
                clearAdditions();
            }
            error_text = ui_text(admitted_failure.message);
            complete_notification(observation, {jobs::State::failed, admitted_failure}, error_text);
            schedule_additions();
        }
        emit changed();
    }
    void SequenceController::task_document(UiText title,
        std::function<tasks::Result<sequence::Document>(std::stop_token)> work,
        std::function<bool(sequence::Document, diagnostics::Failure &)> accept,
        bool writes) {
        if (is_busy) {
            return;
        }
        is_busy = true;
        error_text.clear();
        status_text = title;
        observation.reset();
        std::erase_if(jobs_pending, [](const auto &task) {
            return task.ready();
        });
        const auto notice = application::Notification::CreateProgress(title.value());
        const auto task = this->jobs.launch(
            jobs::Lane::io, "background", [notice, work = std::move(work)](jobs::TaskContext &context) {
            report_notification(notice,
                {"document", localization::message("message.sequence-controller.processing_project_and_sources"), {}});
            return work(context.stop_token());
        });
        current_task = task.view();
        jobs_pending.push_back(current_task);
        observe_job(notice, task.view());
        consume_gui(
            task, this, [this, notice, accept = std::move(accept), writes](tasks::Result<sequence::Document> result) {
            is_busy = false;
            const bool committed = writes && bool(result);
            const bool owned = std::exchange(creating_owned, false);
            UiText error;
            if (result) {
                if (diagnostics::Failure published_failure; !accept(std::move(result).value(), published_failure)) {
                    error = ui_text(published_failure.message);
                }
            } else if (result.error().kind == diagnostics::FailureKind::cancelled) {
                status_text = ui_message("message.sequence-controller.project_operation_cancelled");
            } else {
                error = ui_text(result.error().message);
            }
            error_text = error;
            complete_notification(notice,
                !result ? task_failure(result.error())
                    : !error.isEmpty()
                    ? jobs::Outcome{jobs::State::failed, diagnostics::Failure{"document_publish_failed", error.value()}}
                    : jobs::Outcome{jobs::State::succeeded, {}},
                error);
            if (!error.isEmpty() || !result && !committed) {
                continue_after_save = false;
                pending = {};
            }
            if (owned && !edit.document()) {
                clearAdditions();
            }
            emit changed();
            emit additionsChanged();
            if (close_pending) {
                close_pending = false;
                if (requestClose()) {
                    emit closeReady();
                }
                return;
            }
            schedule_additions();
            if (!is_busy && additions.empty() && library_refresh_pending) {
                update_library();
            }
        });
        emit changed();
    }
    void SequenceController::refresh() {
        if (is_busy) {
            return;
        }
        const auto previous = status_text;
        auto result = std::make_shared<sequence::Scan>();
        task(qcodex::desktop::ui_message("message.sequence-controller.read_animation_project_list"),
            [this, result](std::stop_token stop) -> tasks::Result<void> {
            qcodex::sequence::Scan read_1;
            if (diagnostics::Failure read_1_failure; !this->library.scan(read_1, read_1_failure, stop)) {
                return read_1_failure;
            }
            *result = std::move(read_1);
            return {};
        },
            [this, result, previous](diagnostics::Failure &operation_failure) -> bool {
            rows.clear();
            library_error_rows.clear();
            for (const auto &doc : result->documents) {
                rows.push_back(QVariantMap{{"id", QString::fromStdString(doc.id)},
                    {"name", QString::fromStdString(doc.name)},
                    {"summary",
                        qcodex::desktop::ui_message("message.sequence-controller.objects_clips_seconds",
                            {QString::fromStdString(doc.project.identity.family_id),
                                doc.project.objects.size(),
                                doc.project.clips.size(),
                                sequence::duration(doc.project)})}});
            }
            for (const auto &error : result->errors) {
                library_error_rows.push_back(ui_text(error));
            }
            status_text = edit.document()
                ? previous
                : qcodex::desktop::ui_message("message.sequence-controller.read_animation_projects", {rows.size()});
            emit libraryChanged();
            return true;
        });
    }
    void SequenceController::update_library() {
        library_refresh_pending = true;
        QTimer::singleShot(0, this, [this] {
            if (!is_busy && additions.empty() && !active_addition && library_refresh_pending) {
                library_refresh_pending = false;
                refresh();
            }
        });
    }
    UiText SequenceController::confirmation_title() const {
        return deleting() ? qcodex::desktop::ui_message("message.sequence-controller.delete_animation_project")
                          : qcodex::desktop::ui_message("message.sequence-controller.unsaved_project_changes");
    }
    UiText SequenceController::confirmation_text() const {
        if (deleting()) {
            return pending.value == document_id() && edit.dirty()
                ? qcodex::desktop::ui_message(
                      "message.sequence-controller.delete_this_project_unsaved_changes_will_also_be_discarded")
                : qcodex::desktop::ui_message("message.sequence-controller.delete_this_project_file");
        }
        return qcodex::desktop::ui_message(
            "message.sequence-controller.the_current_project_has_unsaved_changes_save_first_discard_changes_and_continue_or");
    }
    bool SequenceController::deleting() const {
        return pending.action == Action::remove;
    }
    void SequenceController::request(Pending action) {
        if (is_busy) {
            return;
        }
        if (action.action == Action::open && action.value == document_id()) {
            return;
        }
        if (action.action == Action::remove || edit.dirty()) {
            pending = std::move(action);
            emit confirmationRequested();
        } else {
            perform(std::move(action));
        }
    }
    void SequenceController::create(const QString &title) {
        request({Action::create, title, {}});
    }
    void SequenceController::open(const QString &id) {
        request({Action::open, id, {}});
    }
    void SequenceController::close() {
        request({Action::close, {}, {}});
    }
    void SequenceController::remove(const QString &id) {
        if (!id.isEmpty()) {
            request({Action::remove, id, {}});
        }
    }
    void SequenceController::importFile(const QUrl &file) {
        if (file.isLocalFile()) {
            request({Action::import, {}, file});
        }
    }
    void SequenceController::perform(Pending action) {
        clearAdditions();
        if (action.action == Action::close) {
            reset();
            return;
        }
        if (action.action == Action::shutdown) {
            close_approved = true;
            emit closeReady();
            return;
        }
        if (action.action == Action::remove) {
            const auto id = action.value.toStdString();
            task(qcodex::desktop::ui_message("message.sequence-controller.delete_animation_project"),
                [this, id](std::stop_token stop) -> tasks::Result<void> {
                if (diagnostics::Failure validation_failure; !this->library.remove(id, validation_failure, stop)) {
                    return validation_failure;
                }
                return {};
            },
                [this, id](diagnostics::Failure &operation_failure) -> bool {
                if (edit.document() && edit.document()->id == id) {
                    reset();
                }
                status_text = qcodex::desktop::ui_message("message.sequence-controller.project_deleted");
                update_library();
                return true;
            },
                true);
            return;
        }
        if (action.action == Action::create) {
            if (!current) {
                error_text = qcodex::desktop::ui_message(
                    "message.sequence-controller.register_and_select_an_asset_source_first");
                emit changed();
                return;
            }
            const auto registration = *current;
            const auto title = action.value.toStdString();
            task_document(qcodex::desktop::ui_message("ui.SequencePane.new_animation_project"),
                [this, registration, title](std::stop_token stop) -> tasks::Result<sequence::Document> {
                sequence::Document read_1;
                if (diagnostics::Failure read_1_failure; !application::create_sequence(
                        this->library, this->games, registration, title, read_1, read_1_failure, stop)) {
                    return read_1_failure;
                }
                return std::move(read_1);
            },
                [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
                if (!load(std::move(result), operation_failure)) {
                    return false;
                }

                update_library();
                return true;
            },
                true);
        } else if (action.action == Action::open) {
            const auto id = action.value.toStdString();
            task_document(qcodex::desktop::ui_message("message.sequence-controller.open_animation_project"),
                [this, id](std::stop_token stop) -> tasks::Result<sequence::Document> {
                sequence::Document doc;
                if (diagnostics::Failure doc_failure;
                    !application::open_sequence(this->library, this->games, id, doc, doc_failure, stop)) {
                    return doc_failure;
                }
                return std::move(doc);
            },
                [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
                return load(std::move(result), operation_failure);
            });
        } else if (action.action == Action::import) {
            const auto file = std::filesystem::path(action.file.toLocalFile().toStdWString());
            task_document(qcodex::desktop::ui_message("message.sequence-controller.import_qcodex_animation_project"),
                [this, file](std::stop_token stop) -> tasks::Result<sequence::Document> {
                sequence::Document read_2;
                if (diagnostics::Failure read_2_failure;
                    !application::import_sequence(this->library, this->games, file, read_2, read_2_failure, stop)) {
                    return read_2_failure;
                }
                return std::move(read_2);
            },
                [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
                if (!load(std::move(result), operation_failure)) {
                    return false;
                }

                status_text = qcodex::desktop::ui_message("message.sequence-controller.imported_and_opened_a_new_copy");
                update_library();
                return true;
            },
                true);
        }
    }
    void SequenceController::confirm(bool save_first) {
        if (pending.action == Action::none || is_busy) {
            return;
        }
        if (save_first && !deleting()) {
            continue_after_save = true;
            save();
            return;
        }
        auto action = std::move(pending);
        pending = {};
        perform(std::move(action));
    }
    void SequenceController::rejectConfirmation() {
        pending = {};
        continue_after_save = false;
        schedule_additions();
    }
    void SequenceController::after_save() {
        if (continue_after_save) {
            continue_after_save = false;
            auto action = std::move(pending);
            pending = {};
            perform(std::move(action));
        }
    }
    bool SequenceController::requestClose() {
        if (drag) {
            endAssetDrag(drag->token);
        }
        clearAdditions();
        if (close_approved) {
            close_approved = false;
            return true;
        }
        if (is_busy) {
            close_pending = true;
            cancel();
            return false;
        }
        if (!transient && edit.dirty()) {
            pending = {Action::shutdown, {}, {}};
            emit confirmationRequested();
            return false;
        }
        return true;
    }
    void SequenceController::cancel() {
        if (!is_busy) {
            return;
        }
        if (this->observation) {
            this->observation->RequestCancel();
        }
        current_task.cancel();
        status_text = qcodex::desktop::ui_message("message.sequence-controller.cancelling_project_operation");
        emit changed();
    }
    void SequenceController::save() {
        if (transient) {
            return;
        }
        if (!editable()) {
            return;
        }
        const auto doc = *edit.document();
        task_document(qcodex::desktop::ui_message("message.sequence-controller.save_animation_project"),
            [this, doc](std::stop_token stop) -> tasks::Result<sequence::Document> {
            qcodex::sequence::Document read_1;
            if (diagnostics::Failure read_1_failure;
                !this->library.save(doc.id, doc.project, read_1, read_1_failure, stop)) {
                return read_1_failure;
            }
            return std::move(read_1);
        },
            [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
            if (!edit.accept_saved(result, operation_failure)) {
                return false;
            }

            status_text = qcodex::desktop::ui_message("message.sequence-controller.project_saved");
            after_save();
            update_library();
            return true;
        },
            true);
    }
    void SequenceController::rename(const QString &value, const QString &title) {
        if (value.isEmpty() || is_busy) {
            return;
        }
        const auto id = value.toStdString(), name = title.toStdString();
        task_document(qcodex::desktop::ui_message("message.sequence-controller.rename_animation_project"),
            [this, id, name](std::stop_token stop) -> tasks::Result<sequence::Document> {
            qcodex::sequence::Document read_1;
            if (diagnostics::Failure read_1_failure; !this->library.rename(id, name, read_1, read_1_failure, stop)) {
                return read_1_failure;
            }
            return std::move(read_1);
        },
            [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
            if (edit.document() && edit.document()->id == result.id) {
                if (!edit.accept_renamed(result, operation_failure)) {
                    return false;
                }
            }
            status_text =
                qcodex::desktop::ui_message("message.sequence-controller.name_updated_project_identity_unchanged");
            update_library();
            return true;
        },
            true);
    }
    bool SequenceController::load(sequence::Document doc, diagnostics::Failure &operation_failure, bool retire) {
        if (!edit.load(std::move(doc), operation_failure)) {
            return false;
        }
        if (retire) {
            transient = false;
            ++document_epoch;
            clearAdditions();
        }
        this->scope.clear();
        selected_mount_target.reset();
        selected_object_id = edit.document()->project.objects.empty() ? 0 : edit.document()->project.objects.front().id;
        selected_clip_id = selected_track_id = 0;
        current_time = 0;
        status_text = qcodex::desktop::ui_message("message.sequence-controller.project_opened_restoring_scene_sources");
        if (transient && edit.document()->project.clips.empty()) {
            playback_controller.set_project({}, 0, {}, true);
        } else {
            playback_controller.set_project(playback_project(), current_time, edit.document()->id, true);
        }
        emit projectChanged();
        emit selectionChanged();
        emit viewChanged();
        return true;
    }
    void SequenceController::reset() {
        ++document_epoch;
        clearAdditions();
        this->scope.clear();
        selected_mount_target.reset();
        edit.reset();
        transient = false;
        selected_object_id = selected_clip_id = selected_track_id = 0;
        current_time = 0;
        status_text = qcodex::desktop::ui_message("message.sequence-controller.no_project_open");
        playback_controller.set_project({}, 0, {}, true);
        emit projectChanged();
        emit selectionChanged();
        emit changed();
        emit viewChanged();
    }
    QVariantList SequenceController::objects() const {
        QVariantList out;
        if (edit.document()) {
            const auto &objects = transient ? preview_objects[target_kind] : edit.document()->project.objects;
            for (const auto &value : objects) {
                out.push_back(row(value));
            }
        }
        return out;
    }
    QVariantList SequenceController::clips() const {
        QVariantList out;
        if (edit.document()) {
            for (const auto &value : edit.document()->project.clips) {
                out.push_back(row(value));
            }
        }
        return out;
    }
    QVariantList SequenceController::tracks() const {
        QVariantList result;
        if (const auto &document = edit.document()) {
            for (const auto &track : document->project.tracks) {
                result.push_back(track_row(track));
            }
        }
        return result;
    }
    QVariantMap SequenceController::selected_track() const {
        if (const auto &document = edit.document()) {
            const auto &tracks = document->project.tracks;
            const auto found = std::ranges::find(tracks, selected_track_id, &sequence::Track::id);
            if (found != tracks.end()) {
                return track_row(*found);
            }
        }
        return {};
    }
    QVariantMap SequenceController::selected_object() const {
        if (edit.document()) {
            for (const auto &value : edit.document()->project.objects) {
                if (value.id == selected_object_id) {
                    return row(value);
                }
            }
        }
        return {};
    }
    QVariantMap SequenceController::selected_clip() const {
        if (edit.document()) {
            for (const auto &value : edit.document()->project.clips) {
                if (value.id == selected_clip_id) {
                    auto data = row(value);
                    if (value.binding_preference) {
                        data["preferredObject"] = QString::number(value.binding_preference->object);
                        data["preferredScope"] = QString::fromStdString(value.binding_preference->scope);
                    }
                    if (value.binding_branch) {
                        data["bindingBranch"] = QString::fromStdString(value.binding_branch->root);
                        data["bindingBranchExcluded"] = value.binding_branch->exclude;
                        data["hasMask"] = true;
                        if (const auto scene = playback_controller.editor_scene()) {
                            const auto &bones = scene->skeleton.bones;
                            const auto bone =
                                std::ranges::find(bones, value.binding_branch->root, &asset::Bone::identifier);
                            if (bone != bones.end() && bone->name) {
                                data["bindingBranchName"] = QString::fromStdString(*bone->name);
                            }
                        }
                    }
                    return data;
                }
            }
        }
        return {};
    }
    UiText SequenceController::selected_clip_info() const {
        if (edit.document()) {
            for (const auto &value : edit.document()->project.clips) {
                if (value.id == selected_clip_id) {
                    return playback_controller.clip_info(value);
                }
            }
        }
        return {};
    }
    double SequenceController::selected_clip_weight() const {
        if (edit.document()) {
            for (const auto &value : edit.document()->project.clips) {
                if (value.id == selected_clip_id) {
                    return sequence::weight_at(value, current_time);
                }
            }
        }
        return 0;
    }
    void SequenceController::selectObject(const QString &value) {
        selected_object_id = id(value);
        this->scope.clear();
        selected_mount_target.reset();
        selected_clip_id = selected_track_id = 0;
        emit selectionChanged();
        emit changed();
    }
    void SequenceController::selectClip(const QString &value) {
        selected_clip_id = id(value);
        selected_track_id = 0;
        if (edit.document()) {
            for (const auto &clip : edit.document()->project.clips) {
                if (clip.id == selected_clip_id) {
                    selected_object_id = clip.object;
                    selected_track_id = clip.track;
                    this->scope = clip.scope;
                }
            }
        }
        selected_mount_target.reset();
        emit selectionChanged();
        emit changed();
    }
    void SequenceController::selectTrack(const QString &value) {
        if (!edit.document()) {
            return;
        }
        const auto &tracks = edit.document()->project.tracks;
        const auto found = std::ranges::find(tracks, id(value), &sequence::Track::id);
        if (found == tracks.end()) {
            return;
        }
        selected_track_id = found->id;
        selected_object_id = found->object;
        selected_clip_id = 0;
        scope.clear();
        selected_mount_target.reset();
        emit selectionChanged();
        emit changed();
    }
    void SequenceController::addTrack(const QString &label) {
        if (!editable() || label.trimmed().isEmpty()) {
            return;
        }
        sequence::Track value;
        value.label = label.trimmed().toStdString();
        sequence::SourceEditResult result;
        if (diagnostics::Failure failure; !edit.add(std::move(value), result, failure)) {
            error_text = ui_text(failure.message);
            emit changed();
            return;
        }
        selectTrack(QString::number(result.target));
        changed_project();
    }
    sequence::Track *SequenceController::track(sequence::Project &project) const {
        const auto found = std::ranges::find(project.tracks, selected_track_id, &sequence::Track::id);
        return found == project.tracks.end() ? nullptr : &*found;
    }
    void SequenceController::renameTrack(const QString &name) {
        if (!editable() || name.trimmed().isEmpty()) {
            return;
        }
        auto project = edit.document()->project;
        if (auto *selected = track(project)) {
            selected->label = name.trimmed().toStdString();
            apply(std::move(project));
        }
    }
    void SequenceController::editTrack(int mode, double weight, bool muted) {
        if (!editable() || mode < 0 || mode > 2 || !std::isfinite(weight)) {
            return;
        }
        auto project = edit.document()->project;
        if (auto *selected = track(project)) {
            selected->mode = mode == 0 ? asset::AnimPlaybackMode::additive
                : mode == 1            ? asset::AnimPlaybackMode::lerp_to_target
                                       : asset::AnimPlaybackMode::relative_rotation;
            selected->weight = static_cast<float>((std::clamp)(weight, 0., 1.));
            selected->muted = muted;
            apply(std::move(project));
        }
    }
    void SequenceController::setTrackParent(const QString &parent) {
        if (!editable()) {
            return;
        }
        auto project = edit.document()->project;
        if (auto *selected = track(project)) {
            selected->parent = id(parent);
            apply(std::move(project));
        }
    }
    void SequenceController::setTrackBlendValue(bool point, const QString &value) {
        if (!editable()) {
            return;
        }
        std::optional<float> number;
        const auto text = value.trimmed();
        if (!text.isEmpty()) {
            bool converted = false;
            const auto parsed = text.toFloat(&converted);
            if (!converted || !std::isfinite(parsed)) {
                return;
            }
            number = parsed;
        }
        auto project = edit.document()->project;
        if (auto *selected = track(project)) {
            (point ? selected->blend_position : selected->blend_input) = number;
            apply(std::move(project));
        }
    }
    void SequenceController::reorderTrack(int direction) {
        if (!editable() || !direction) {
            return;
        }
        auto project = edit.document()->project;
        const auto *selected = track(project);
        if (!selected) {
            return;
        }
        const auto index = selected - project.tracks.data();
        const auto step = direction < 0 ? -1 : 1;
        for (auto next = index + step; next >= 0 && next < static_cast<std::ptrdiff_t>(project.tracks.size());
            next += step) {
            auto &other = project.tracks[next];
            if (other.parent == selected->parent) {
                std::swap(project.tracks[index], other);
                apply(std::move(project));
                return;
            }
        }
    }
    void SequenceController::moveTrack(const QString &value, const QString &destination) {
        if (!editable() || value == destination) {
            return;
        }
        auto project = edit.document()->project;
        auto from = std::ranges::find(project.tracks, id(value), &sequence::Track::id);
        auto to = std::ranges::find(project.tracks, id(destination), &sequence::Track::id);
        if (from == project.tracks.end() || to == project.tracks.end() || from->parent != to->parent) {
            return;
        }
        if (from < to) {
            std::rotate(from, from + 1, to + 1);
        } else {
            std::rotate(to, from, from + 1);
        }
        if (apply(std::move(project))) {
            const auto &clips = edit.document()->project.clips;
            const auto track_id = id(value);
            const auto clip = std::ranges::find(clips, track_id, &sequence::Clip::track);
            if (transient && clip != clips.end()) {
                selectClip(QString::number(clip->id));
            } else {
                selectTrack(value);
            }
        }
    }
    void SequenceController::removeTrack() {
        if (!editable()) {
            return;
        }
        auto project = edit.document()->project;
        const auto *selected = track(project);
        if (!selected) {
            return;
        }
        const auto removed = selected->id;
        const auto parent = selected->parent;
        std::erase_if(project.tracks, [removed](const auto &other) {
            return other.id == removed;
        });
        for (auto &other : project.tracks) {
            if (other.parent == removed) {
                other.parent = parent;
                other.blend_position.reset();
            }
        }
        if (transient) {
            std::erase_if(project.clips, [removed](const auto &clip) {
                return clip.track == removed;
            });
        } else {
            for (auto &clip : project.clips) {
                if (clip.track == removed) {
                    clip.track = parent;
                }
            }
        }
        if (apply(std::move(project))) {
            selectObject(QString::number(selected_object_id));
        }
    }
    sequence::Clip *SequenceController::clip(sequence::Project &p) const {
        const auto found = std::ranges::find(p.clips, selected_clip_id, &sequence::Clip::id);
        return found == p.clips.end() ? nullptr : &*found;
    }
    sequence::Object *SequenceController::object(sequence::Project &p) const {
        const auto found = std::ranges::find(p.objects, selected_object_id, &sequence::Object::id);
        return found == p.objects.end() ? nullptr : &*found;
    }
    bool SequenceController::apply(sequence::Project project) {
        if (!editable()) {
            return false;
        }
        bool project_changed;
        if (diagnostics::Failure failure; !edit.apply(std::move(project), project_changed, failure)) {
            error_text = ui_text(failure.message);
            emit changed();
            return false;
        }
        if (project_changed) {
            changed_project();
        }
        return project_changed;
    }
    void SequenceController::changed_project() {
        current_time = (std::clamp)(current_time, 0.f, float(duration()));
        error_text.clear();
        playback_controller.set_project(playback_project(), current_time, edit.document()->id);
        emit projectChanged();
        emit selectionChanged();
        emit changed();
        emit viewChanged();
    }
    void SequenceController::set_preview_objects(int kind, std::vector<sequence::Object> value) {
        if (preview_objects[kind] == value) {
            return;
        }
        preview_objects[kind] = std::move(value);
        update_preview_objects();
    }
    void SequenceController::setPreviewTarget(int kind) {
        if (kind < 0 || kind >= int(preview_objects.size()) || target_kind == kind) {
            return;
        }
        target_kind = kind;
        if (transient && edit.document()) {
            changed_project();
        } else {
            emit changed();
        }
    }
    void SequenceController::update_preview_objects() {
        if (!transient || !editable()) {
            return;
        }
        auto project = edit.document()->project;
        project.objects.clear();
        for (const auto &objects : preview_objects) {
            project.objects.append_range(objects);
        }
        const auto contains = [&](std::uint64_t object) {
            return std::ranges::find(project.objects, object, &sequence::Object::id) != project.objects.end();
        };
        for (auto &clip : project.clips) {
            if (!contains(clip.object)) {
                clip.object = 0;
                clip.scope.clear();
            }
            if (clip.binding_preference && !contains(clip.binding_preference->object)) {
                clip.binding_preference.reset();
            }
            if (clip.binding_branch && !contains(clip.binding_branch->object)) {
                clip.binding_branch.reset();
            }
        }
        for (auto &track : project.tracks) {
            if (!contains(track.object)) {
                track.object = 0;
            }
        }
        apply(std::move(project));
    }
    sequence::Project SequenceController::playback_project() const {
        auto project = edit.document()->project;
        if (!transient) {
            return project;
        }
        project.objects = preview_objects[target_kind];
        const auto contains = [&](std::uint64_t object) {
            return std::ranges::find(project.objects, object, &sequence::Object::id) != project.objects.end();
        };
        for (auto &clip : project.clips) {
            if (clip.object && !contains(clip.object)) {
                clip.object = 0;
                clip.scope.clear();
            }
            if (clip.binding_preference && !contains(clip.binding_preference->object)) {
                clip.binding_preference.reset();
            }
            if (clip.binding_branch && !contains(clip.binding_branch->object)) {
                clip.binding_branch.reset();
            }
        }
        for (auto &track : project.tracks) {
            if (track.object && !contains(track.object)) {
                track.object = 0;
            }
        }
        return project;
    }
    void SequenceController::removeObject() {
        if (!editable() || !selected_object_id) {
            return;
        }
        auto p = edit.document()->project;
        sequence::remove_object(p, selected_object_id);
        apply(std::move(p));
        selected_object_id = selected_clip_id = selected_track_id = 0;
        emit selectionChanged();
        emit changed();
    }
    QVariantList SequenceController::camera_keys() const {
        QVariantList result;
        if (const auto &document = edit.document()) {
            for (const auto &key : document->project.camera_keys) {
                result.push_back(key.time);
            }
        }
        return result;
    }
    void SequenceController::captureCameraKey(const QVariantList &position, const QVariantList &rotation, bool snap) {
        if (!editable() || position.size() != 3 || rotation.size() != 4) {
            return;
        }
        const auto time = snap ? std::round(current_time * 30) / 30 : current_time;
        sequence::CameraKey key{time};
        const auto read = [](const QVariantList &values, auto &components) {
            for (std::size_t n = 0; n < components.size(); ++n) {
                bool converted = false;
                components[n] = values[qsizetype(n)].toFloat(&converted);
                if (!converted || !std::isfinite(components[n])) {
                    return false;
                }
            }
            return true;
        };
        if (!read(position, key.position) || !read(rotation, key.rotation)) {
            return;
        }
        auto p = edit.document()->project;
        auto &keys = p.camera_keys;
        if (keys.empty()) {
            p.camera_scene_space = true;
        }
        if (p.camera_scene_space && !playback_controller.camera_position_in_scene(key.position)) {
            return;
        }
        const auto next = std::ranges::lower_bound(keys, time, {}, &sequence::CameraKey::time);
        if (next != keys.end() && next->time == time) {
            *next = key;
        } else {
            keys.insert(next, key);
        }
        apply(std::move(p));
    }
    void SequenceController::removeCameraKey(int index) {
        if (!editable() || index < 0) {
            return;
        }
        auto p = edit.document()->project;
        if (static_cast<std::size_t>(index) >= p.camera_keys.size()) {
            return;
        }
        p.camera_keys.erase(p.camera_keys.begin() + index);
        if (p.camera_keys.empty()) {
            p.camera_scene_space = false;
        }
        apply(std::move(p));
    }
    void SequenceController::removeClip() {
        if (!editable() || !selected_clip_id) {
            return;
        }
        auto p = edit.document()->project;
        sequence::remove_clip(p, selected_clip_id);
        apply(std::move(p));
        selected_clip_id = 0;
        emit selectionChanged();
        emit changed();
    }
    void SequenceController::editObject(int field, double value) {
        if (!editable() || !std::isfinite(value)) {
            return;
        }
        auto p = edit.document()->project;
        if (auto *target = object(p)) {
            if (field >= 0 && field < 3) {
                sequence::set_object_translation(*target, std::size_t(field), float(value));
            } else if (field == 3) {
                sequence::set_object_yaw(*target, float(value));
            } else {
                return;
            }
            apply(std::move(p));
        }
    }
    void SequenceController::editClip(int field, double value) {
        if (!editable() || !std::isfinite(value)) {
            return;
        }
        auto p = edit.document()->project;
        if (auto *target = clip(p)) {
            switch (field) {
            case 0:
                sequence::set_clip_start(*target, float(value));
                break;
            case 1:
                sequence::resize_clip(*target, value);
                break;
            case 2:
                sequence::set_clip_source_in(*target, float(value));
                break;
            case 3:
                sequence::set_clip_speed(*target, float(value));
                break;
            case 4:
                sequence::set_clip_weight(*target, float(value), current_time);
                break;
            case 5:
                sequence::set_clip_mode(*target,
                    value == 0       ? asset::AnimPlaybackMode::additive
                        : value == 2 ? asset::AnimPlaybackMode::relative_rotation
                                     : asset::AnimPlaybackMode::lerp_to_target);
                break;
            case 6:
                sequence::set_clip_looping(*target, value != 0);
                break;
            default:
                return;
            }
            apply(std::move(p));
        }
    }
    void SequenceController::toggleClip(bool solo) {
        toggleClipById(QString::number(selected_clip_id), solo);
    }
    void SequenceController::toggleClipById(const QString &value, bool solo) {
        if (!editable()) {
            return;
        }
        auto p = edit.document()->project;
        const auto target = std::ranges::find(p.clips, id(value), &sequence::Clip::id);
        if (target == p.clips.end()) {
            return;
        }
        sequence::toggle_clip(*target, solo);
        apply(std::move(p));
    }
    void SequenceController::reorderClip(int direction) {
        if (!editable()) {
            return;
        }
        auto p = edit.document()->project;
        sequence::reorder_clip(p, selected_clip_id, direction);
        apply(std::move(p));
    }
    void SequenceController::moveClip(const QString &value, double start, bool snap, const QString &track_id) {
        if (!editable() || !std::isfinite(start)) {
            return;
        }
        auto p = edit.document()->project;
        const auto found = std::ranges::find(p.clips, id(value), &sequence::Clip::id);
        if (found == p.clips.end()) {
            return;
        }
        if (snap) {
            start = std::round(start * 30) / 30;
        }
        if (!track_id.isEmpty()) {
            found->track = id(track_id);
        }
        sequence::move_clip(*found, float(start));
        if (apply(std::move(p))) {
            selectClip(value);
        }
    }
    void SequenceController::trimClip(const QString &value, bool left, double delta, bool snap) {
        if (!editable() || !std::isfinite(delta) || std::abs(delta) < .0001) {
            return;
        }
        auto p = edit.document()->project;
        const auto found = std::ranges::find(p.clips, id(value), &sequence::Clip::id);
        if (found == p.clips.end()) {
            return;
        }
        if (snap) {
            delta = std::round(delta * 30) / 30;
        }
        sequence::trim_clip(*found, left, delta);
        apply(std::move(p));
    }
    void SequenceController::weightKey(bool clear) {
        if (!editable()) {
            return;
        }
        auto p = edit.document()->project;
        if (auto *target = clip(p)) {
            if (clear) {
                sequence::clear_weight_keys(*target);
            } else {
                sequence::insert_weight_key(*target, current_time);
            }
            apply(std::move(p));
        }
    }
    void SequenceController::setClipEventWeight(const QString &source_clip, const QStringList &markers) {
        if (!editable()) {
            return;
        }
        auto project = edit.document()->project;
        auto *target = clip(project);
        if (!target) {
            return;
        }
        if (source_clip.isEmpty()) {
            target->event_weight.reset();
        } else {
            sequence::EventWeight binding;
            binding.source_clip = id(source_clip);
            if (markers.size() != std::ssize(binding.markers) ||
                std::ranges::find(project.clips, binding.source_clip, &sequence::Clip::id) == project.clips.end()) {
                return;
            }
            std::ranges::transform(markers, binding.markers.begin(), [](const QString &marker) {
                return marker.toStdString();
            });
            target->event_weight = std::move(binding);
        }
        apply(std::move(project));
    }
    void SequenceController::setClipEventSample(
        const QString &source_clip, const QString &marker, double before, double after) {
        if (!editable()) {
            return;
        }
        auto project = edit.document()->project;
        auto *target = clip(project);
        if (!target) {
            return;
        }
        if (source_clip.isEmpty()) {
            target->event_sample.reset();
        } else {
            const auto source = id(source_clip);
            if (source == target->id || marker.isEmpty() || !(before >= 0 && before <= 1 && after >= 0 && after <= 1) ||
                std::ranges::find(project.clips, source, &sequence::Clip::id) == project.clips.end()) {
                return;
            }
            target->event_sample = sequence::EventSample{source, marker.toStdString(), {float(before), float(after)}};
        }
        apply(std::move(project));
    }
    void SequenceController::undo() {
        if (!editable()) {
            return;
        }
        bool result_value;
        if (diagnostics::Failure result_failure; !edit.undo(result_value, result_failure)) {
            error_text = ui_text(result_failure.message);
            emit changed();
            return;
        }
        if (result_value) {
            selected_clip_id = 0;
            changed_project();
        }
    }
    void SequenceController::redo() {
        if (!editable()) {
            return;
        }
        bool result_value;
        if (diagnostics::Failure result_failure; !edit.redo(result_value, result_failure)) {
            error_text = ui_text(result_failure.message);
            emit changed();
            return;
        }
        if (result_value) {
            selected_clip_id = 0;
            changed_project();
        }
    }
    void SequenceController::seek(double time) {
        if (!std::isfinite(time)) {
            return;
        }
        current_time = float((std::clamp)(time, 0., duration()));
        playback_controller.seek(current_time);
        emit viewChanged();
    }

} // namespace qcodex::desktop
