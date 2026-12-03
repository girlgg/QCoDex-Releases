#include <qcodex/application/sequences.hpp>
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "sequence_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <QTimer>
#include <QUuid>
#include <algorithm>
#include <set>

namespace qcodex::desktop {
    namespace {
        bool same(const source::Registration &r, const sequence::Project &p) {
            return r.id == p.resource_id && r.installation.identity == p.identity;
        }
        std::uint64_t object_id(const QString &value) {
            bool ok = false;
            const auto id = value.toULongLong(&ok);
            return ok ? id : 0;
        }
    } // namespace
    bool SequenceController::can_add_model() const {
        return asset_browser_active && browser_model && browser_registration && browser_asset &&
            browser_asset->identity == browser_registration->installation.identity &&
            (!this->edit.document() || same(*browser_registration, this->edit.document()->project));
    }
    bool SequenceController::can_add_animation() const {
        return asset_browser_active && browser_animation && browser_registration && browser_asset &&
            this->edit.document() && same(*browser_registration, this->edit.document()->project) &&
            !this->edit.document()->project.objects.empty();
    }
    bool SequenceController::addSelectedAsset(int lod) {
        if (browser_model) {
            return enqueue_native(false, false, lod);
        }
        if (browser_animation) {
            return enqueue_native(true, false);
        }
        return false;
    }
    bool SequenceController::addSelectedToSequence() {
        if (!asset_browser_active || !browser_animation || !browser_registration || !browser_asset) {
            return false;
        }
        Addition add;
        add.registration = *browser_registration;
        add.native = *browser_asset;
        add.animation = true;
        add.independent_track = true;
        return enqueue(std::move(add));
    }
    bool SequenceController::enqueue_native(bool animation, bool replace, int lod) {
        if (!browser_registration || !browser_asset || !asset_browser_active ||
            !(animation ? browser_animation : browser_model)) {
            error_text = qcodex::desktop::ui_message(
                "message.additions.select_the_corresponding_native_asset_from_a_registered_game");
            emit changed();
            return false;
        }
        Addition add;
        add.registration = *browser_registration;
        add.native = *browser_asset;
        add.animation = animation;
        add.replace = replace;
        add.lod = lod;
        return enqueue(std::move(add));
    }
    bool SequenceController::enqueue(Addition add) {
        if (pending.action != Action::none || close_pending || add.lod < 0) {
            return false;
        }
        if ((this->edit.document() && !same(add.registration, this->edit.document()->project)) ||
            (!this->edit.document() && !this->additions.empty() &&
                (add.registration.id != this->additions.front()->registration.id ||
                    add.registration.installation.identity !=
                        this->additions.front()->registration.installation.identity))) {
            error_text = qcodex::desktop::ui_message(
                "message.additions.this_source_does_not_belong_to_the_registered_installation_of_the_current_or");
            emit changed();
            return false;
        }
        if (add.replace && (!this->edit.document() ||
                (add.animation ? !selected_clip_id : !selected_object_id || !this->scope.empty()))) {
            error_text = qcodex::desktop::ui_message(
                "message.additions.select_an_actual_complete_object_or_clip_before_replacing_its_source");
            emit changed();
            return false;
        }
        if (add.native && add.native->identity != add.registration.installation.identity) {
            return false;
        }
        add.id = ++addition_id;
        add.epoch = document_epoch;
        add.object = add.animation ? 0 : selected_object_id;
        add.clip = selected_clip_id;
        add.track = add.independent_track ? 0 : selected_track_id;
        add.selection = {selected_object_id, this->scope, selected_clip_id, selected_track_id};
        add.start = add.independent_track ? 0 : current_time;
        add.observation = application::Notification::CreateProgress(
            (add.animation        ? qcodex::desktop::ui_message("message.additions.add_animation_source")
                    : add.replace ? qcodex::desktop::ui_message("message.additions.replace_model_source")
                                  : qcodex::desktop::ui_message("message.additions.add_model_composition_source"))
                .value());
        add.observation->SetDetail(
            qcodex::localization::message("message.additions.waiting_in_the_editor_addition_queue"));
        const auto id = add.id;
        bind_notification_cancel(add.observation, [this, id] {
            cancel_addition(id);
        });
        this->additions.push_back(std::make_shared<Addition>(std::move(add)));
        emit additionsChanged();
        emit projectRequested();
        schedule_additions();
        return true;
    }
    void SequenceController::schedule_additions() {
        if (additions_scheduled) {
            return;
        }
        additions_scheduled = true;
        QTimer::singleShot(0, this, [this] {
            additions_scheduled = false;
            pump_additions();
        });
    }
    void SequenceController::pump_additions() {
        if (is_busy || pending.action != Action::none || close_pending) {
            return;
        }
        update_preview_objects();
        if (this->additions.empty()) {
            return;
        }
        if (this->additions.front()->independent_track && playback_controller.busy()) {
            return;
        }
        if (!this->edit.document()) {
            if (const auto &first = *this->additions.front(); first.independent_track) {
                sequence::Document document;
                document.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                document.name = "动画序列";
                document.project.resource_id = first.registration.id;
                document.project.identity = first.registration.installation.identity;
                for (const auto &objects : preview_objects) {
                    document.project.objects.append_range(objects);
                }
                diagnostics::Failure failure;
                transient = true;
                if (!load(std::move(document), failure, false)) {
                    transient = false;
                    error_text = ui_text(failure.message);
                    clearAdditions();
                    emit changed();
                    return;
                }
                emit changed();
            } else {
                create_owned(this->additions.front()->registration);
                return;
            }
        }
        auto add = std::move(this->additions.front());
        this->additions.pop_front();
        emit additionsChanged();
        if (add->epoch != document_epoch || !same(add->registration, this->edit.document()->project)) {
            complete_notification(add->observation,
                {jobs::State::cancelled, {}},
                qcodex::desktop::ui_message(
                    "message.additions.the_document_associated_with_the_addition_request_changed"));
            schedule_additions();
            return;
        }
        active_addition = add;
        start_addition(std::move(add));
    }
    void SequenceController::cancel_addition(std::uint64_t id) {
        const auto found = std::ranges::find_if(this->additions, [id](const auto &add) {
            return add->id == id;
        });
        if (found != this->additions.end()) {
            auto observation = (*found)->observation;
            this->additions.erase(found);
            complete_notification(observation,
                {jobs::State::cancelled, {}},
                qcodex::desktop::ui_message("message.additions.pending_addition_request_cancelled"));
            if (this->additions.empty() && creating_owned) {
                current_task.cancel();
            }
            emit additionsChanged();
            return;
        }
        if (active_addition && active_addition->id == id) {
            active_addition->observation->RequestCancel();
            current_task.cancel();
        }
    }
    void SequenceController::clearAdditions() {
        for (const auto &add : this->additions) {
            complete_notification(add->observation,
                {jobs::State::cancelled, {}},
                qcodex::desktop::ui_message(
                    "message.additions.document_operation_cancelled_the_pending_addition_request"));
        }
        this->additions.clear();
        if (active_addition) {
            active_addition->observation->RequestCancel();
            current_task.cancel();
        }
        if (creating_owned) {
            current_task.cancel();
        }
        emit additionsChanged();
    }
    void SequenceController::create_owned(const source::Registration &captured) {
        creating_owned = true;
        task_document(
            qcodex::desktop::ui_message("message.additions.create_an_animation_project_for_an_explicit_addition"),
            [this, captured](std::stop_token stop) -> tasks::Result<sequence::Document> {
            source::Registration registered;
            if (diagnostics::Failure registered_failure;
                !games.inspect(captured.id, registered, registered_failure, stop)) {
                return registered_failure;
            }
            if (registered.installation.identity != captured.installation.identity) {
                return diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message(
                        "message.additions.the_registered_build_for_the_pending_source_changed")};
            }
            qcodex::sequence::Scan existing;
            if (diagnostics::Failure existing_failure; !library.scan(existing, existing_failure, stop)) {
                return existing_failure;
            }
            std::set<std::string> names;
            for (const auto &doc : existing.documents) {
                names.insert(doc.name);
            }
            std::string title = localization::render(localization::message("ui.SequencePane.new_animation"));
            for (unsigned n = 2; names.contains(title); ++n) {
                title =
                    localization::render(localization::message("ui.SequencePane.new_animation_2", {std::to_string(n)}));
            }
            sequence::Project project;
            project.resource_id = registered.id;
            project.identity = registered.installation.identity;
            qcodex::sequence::Document read_1;
            if (diagnostics::Failure read_1_failure;
                !library.create(std::move(title), std::move(project), read_1, read_1_failure, stop)) {
                return read_1_failure;
            }
            return std::move(read_1);
        },
            [this](sequence::Document result, diagnostics::Failure &operation_failure) -> bool {
            if (!load(std::move(result), operation_failure, false)) {
                return false;
            }

            status_text =
                qcodex::desktop::ui_message("message.additions.project_created_continuing_the_explicit_addition");
            update_library();
            return true;
        },
            true);
    }
    void SequenceController::start_addition(std::shared_ptr<const Addition> add) {
        auto result = std::make_shared<application::SequenceSource>();
        task(add->animation ? qcodex::desktop::ui_message("message.additions.read_project_animation_source")
                            : qcodex::desktop::ui_message("message.additions.read_project_model_composition_source"),
            [this, add, result](std::stop_token stop) -> tasks::Result<void> {
            qcodex::application::SequenceSource prepared;
            if (diagnostics::Failure prepared_failure; !application::prepare_sequence_source(games,
                    catalog,
                    characters,
                    weapons,
                    {add->registration, add->native, add->composition, add->animation, std::uint32_t(add->lod)},
                    prepared,
                    prepared_failure,
                    stop)) {
                return prepared_failure;
            }
            *result = std::move(prepared);

            return {};
        },
            [this, add, result](diagnostics::Failure &operation_failure) -> bool {
            if (!this->edit.document() || add->epoch != document_epoch ||
                !same(add->registration, this->edit.document()->project)) {
                operation_failure = diagnostics::Failure{"document_changed",
                    qcodex::localization::message("message.additions.the_target_document_for_the_addition_changed")};
                return false;
            }
            sequence::SourceEditResult edited;
            if (add->animation) {
                sequence::AnimationEdit request;
                request.source = result->animation;
                request.label = result->label;
                request.object = add->object;
                request.scope = add->scope;
                request.start = add->start;
                request.track = add->track;
                if (add->replace) {
                    request.replace_clip = add->clip;
                }
                if (!this->edit.add(request, edited, operation_failure)) {
                    return false;
                }
            } else {
                sequence::ModelEdit request;
                request.label = result->label;
                if (result->composition) {
                    request.source = result->composition;
                    request.selection = result->composition->selection;
                } else if (result->model) {
                    request.source = result->model;
                    request.selection = sequence::ModelSource{result->model->asset.asset_id, std::uint32_t(add->lod)};
                }
                if (add->replace) {
                    request.replace_object = add->object;
                }
                if (!this->edit.add(request, edited, operation_failure)) {
                    return false;
                }
            }
            if (!edited.changed) {
                return true;
            }
            changed_project();
            const auto target = edited.target;
            if (std::tuple{selected_object_id, this->scope, selected_clip_id, selected_track_id} == add->selection) {
                if (add->animation) {
                    selectClip(QString::number(target));
                } else {
                    selected_object_id = target;
                    this->scope.clear();
                    selected_clip_id = selected_track_id = 0;
                    selected_mount_target.reset();
                }
            }
            status_text = add->animation
                ? qcodex::desktop::ui_message("message.additions.animation_source_added")
                : qcodex::desktop::ui_message("message.additions.model_composition_source_added");
            emit selectionChanged();
            emit changed();

            return true;
        },
            false,
            add->observation,
            jobs::Lane::backend);
    }
    void SequenceController::add_character(
        const QString &registration, const composition::CharacterSelection &value, bool replace) {
        add_composition(registration, value, replace);
    }
    void SequenceController::add_composition(
        const QString &registration, const composition::ModelSource &source, bool replace) {
        if (!current || current->id != registration.toStdString() || !current_game_compatible()) {
            error_text = qcodex::desktop::ui_message(
                "message.additions.the_assembly_source_is_incompatible_with_the_project_s_registered_installation");
            emit changed();
            return;
        }
        if (diagnostics::Failure validated_failure; !composition::validate_source(source, validated_failure)) {
            error_text = ui_text(validated_failure.message);
            emit changed();
            return;
        }
        Addition add;
        add.registration = *current;
        add.composition = source;
        add.replace = replace;
        enqueue(std::move(add));
    }
    QString SequenceController::beginAssetDrag() {
        if (!browser_registration || !browser_asset || !asset_browser_active ||
            (!browser_model && !browser_animation)) {
            return {};
        }
        drag = DragSource{QUuid::createUuid().toString(QUuid::WithoutBraces),
            *browser_registration,
            *browser_asset,
            browser_model,
            browser_animation};
        emit dragChanged();
        return drag->token;
    }
    void SequenceController::endAssetDrag(const QString &token) {
        if (!drag || drag->token != token) {
            return;
        }
        drag.reset();
        emit dragChanged();
    }
    bool SequenceController::acceptsAssetDrop(const QString &token, bool animation, const QString &object) const {
        if (!drag || drag->token != token || !(animation ? drag->animation : drag->model) ||
            pending.action != Action::none) {
            return false;
        }
        if (this->edit.document() && !same(drag->registration, this->edit.document()->project)) {
            return false;
        }
        if (animation) {
            return this->edit.document() && !this->edit.document()->project.objects.empty() &&
                (!object_id(object) ||
                    std::ranges::any_of(this->edit.document()->project.objects, [&](const auto &value) {
                        return value.id == object_id(object);
                    }));
        }
        return true;
    }
    bool SequenceController::dropAsset(const QString &token,
        bool animation,
        const QString &object,
        const QString &scope,
        double start,
        bool snap,
        const QString &track) {
        if (!acceptsAssetDrop(token, animation, object) || !std::isfinite(start)) {
            return false;
        }
        if (snap) {
            start = std::round(start * 30) / 30;
        }
        const auto time = static_cast<float>(std::max(0., start));
        if (!std::isfinite(time)) {
            return false;
        }
        Addition add;
        add.registration = drag->registration;
        add.native = drag->asset;
        add.animation = animation;
        if (!enqueue(std::move(add))) {
            return false;
        }
        auto &queued = *this->additions.back();
        queued.start = time;
        if (animation) {
            queued.object = object_id(object);
            queued.scope = scope.toStdString();
            queued.track = object_id(track);
        }
        return true;
    }
    void SequenceController::refresh_animation_targets() {
        QVariantList out{
            QVariantMap{{"object", QStringLiteral("0")},
                {"scope", QString{}},
                {"label", qcodex::desktop::ui_message("ui.AnimationTracks.whole_assembly")}}};
        const auto scene = playback_controller.editor_scene();
        if (this->edit.document()) {
            const auto &objects = transient ? preview_objects[target_kind] : this->edit.document()->project.objects;
            for (const auto &object : objects) {
                const sequence::ObjectRig *rig = nullptr;
                if (scene) {
                    for (const auto &candidate : scene->objects) {
                        if (candidate.id == object.id) {
                            rig = &candidate;
                        }
                    }
                }
                out.push_back(QVariantMap{{"object", QString::number(object.id)},
                    {"scope", QString{}},
                    {"label", QString::fromStdString(object.label)}});
                if (rig) {
                    for (const auto &scope : rig->scopes) {
                        out.push_back(QVariantMap{{"object", QString::number(object.id)},
                            {"scope", QString::fromStdString(scope.id)},
                            {"label",
                                QString::fromStdString(
                                    object.label == scope.label ? object.label : object.label + " · " + scope.label)}});
                    }
                }
            }
        }
        if (out != animation_target_rows) {
            animation_target_rows = std::move(out);
            emit animationTargetsChanged();
        }
    }
} // namespace qcodex::desktop
