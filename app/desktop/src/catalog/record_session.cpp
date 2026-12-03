#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "catalog_controller.hpp"
#include "tasks/outcome.hpp"
#include "tasks/transfer_tasks.hpp"

namespace qcodex::desktop {
    void CatalogController::cancel_records() {
        for (const auto &read : record_reads) {
            read.observation->RequestCancel();
            read.session.cancel();
        }
    }
    void CatalogController::readRecord() {
        begin_record_preview(false);
    }
    void CatalogController::openOriginalAsset(const QString &document) {
        if (closing || !current_installation) {
            return;
        }
        const asset::AssetRef *ref = nullptr;
        QString name;
        if (document == QStringLiteral("audio")) {
            ref = audio_controller.original_asset();
            name = audio_controller.name();
        } else if (document == QStringLiteral("animation")) {
            ref = animation_controller.original_asset();
            name = animation_controller.name();
        } else if (document == QStringLiteral("physics")) {
            const auto *preview = qobject_cast<GeometryPreview *>(media_workspace.documents()[0]->geometry_preview());
            const auto scene = preview ? preview->scene() : nullptr;
            if (scene && scene->collision) {
                read_original_asset(scene->collision->source->source, {});
            }
            return;
        } else {
            const auto media = media_workspace.documents();
            const auto index = document == QStringLiteral("model") ? 0
                : document == QStringLiteral("material")           ? 1
                : document == QStringLiteral("image")              ? 2
                : document == QStringLiteral("map")                ? 3
                : document == QStringLiteral("shape")              ? 4
                                                                   : -1;
            if (index < 0) {
                return;
            }
            ref = media[index]->original_asset();
            if (media[index]->inspection_image()) {
                name = media[index]->image_info().value(QStringLiteral("name")).toString();
            } else if (index == static_cast<int>(MediaDocument::Kind::shape)) {
                name = media[index]->geometry().info().value(QStringLiteral("name")).toString();
            } else {
                name = media[index]->selected().value(QStringLiteral("name")).toString();
            }
        }
        if (ref) {
            read_original_asset(*ref, std::move(name));
        } else {
            cancel_original_asset();
            data_preview.show({});
            raw_error = qcodex::desktop::ui_message("ui.DataPreview.no_original_asset");
            emit dataPreviewRequested();
            emit changed();
        }
    }

    void CatalogController::cancel_original_asset() {
        ++raw_epoch;
        raw_task.cancel();
        raw_reading = false;
        raw_error.clear();
    }

    void CatalogController::read_original_asset(const asset::AssetRef &ref, QString name) {
        if (closing || !current_installation) {
            return;
        }
        cancel_original_asset();
        const auto epoch = raw_epoch;
        const auto installation = *current_installation;
        auto result = std::make_shared<std::shared_ptr<const asset::SourceRecord>>();
        if (name.isEmpty()) {
            name = QString::fromStdString(ref.native_key.value_or(ref.asset_id));
        }
        data_preview.show({}, name);
        raw_reading = true;
        emit dataPreviewRequested();
        reap();
        jobs::TaskHandle admitted;
        diagnostics::Failure admission_failure;
        if (jobs.launch(jobs::Lane::io,
                [this, result, installation, ref](std::stop_token stop) -> tasks::Result<void> {
            diagnostics::Failure failure;
            if (!service.record_shared(installation, ref, *result, failure, stop)) {
                return failure;
            }
            return {};
        },
                admitted,
                admission_failure,
                [this, result, epoch, name = std::move(name), dispatch = gui_dispatcher(this)](
                    const jobs::Outcome &outcome) {
            dispatch([this, result, epoch, name, outcome] {
                if (closing || epoch != raw_epoch) {
                    return;
                }
                raw_reading = false;
                if (outcome.state == jobs::State::succeeded && *result) {
                    diagnostics::Failure failure;
                    if ((*result)->lease && (*result)->lease->verify(failure)) {
                        const auto data_failure = (*result)->data_failure;
                        if ((*result)->data) {
                            data_preview.show(std::move(*result), name);
                        } else {
                            raw_error = data_failure ? ui_text(data_failure->message)
                                                     : qcodex::desktop::ui_message("ui.DataPreview.unavailable");
                        }
                    } else if ((*result)->lease) {
                        raw_error = ui_text(failure.message);
                    } else {
                        raw_error = qcodex::desktop::ui_message("ui.DataPreview.unavailable");
                    }
                } else if (outcome.state != jobs::State::cancelled) {
                    raw_error = task_error(outcome, qcodex::desktop::ui_message("ui.DataPreview.unavailable"));
                }
                emit changed();
            }, [](diagnostics::Failure) {
            });
        })) {
            raw_task = admitted;
            tasks.push_back(std::move(admitted));
        } else {
            raw_reading = false;
            raw_error = ui_text(admission_failure.message);
        }
        emit changed();
    }

    void CatalogController::begin_record_preview(bool data) {
        if (closing || !current_installation || !selected_ref || is_reading ||
            !selected_index.value(QStringLiteral("recordAvailable")).toBool()) {
            return;
        }
        if (data) {
            cancel_original_asset();
            raw_reading = true;
            data_preview.show({}, selected_index.value(QStringLiteral("name")).toString());
            emit dataPreviewRequested();
        } else {
            emit contentRequested();
        }
        reap();
        const auto epoch = ++text_epoch;
        is_reading = true;
        text_error_text.clear();
        auto observation = application::Notification::CreateProgress(
            (qcodex::desktop::ui_message("message.record-session.inspect_record",
                 {QString::fromStdString(selected_ref->native_key.value_or(selected_ref->asset_id))}))
                .value());
        text_observation = observation;
        observation->SetDetail(localization::message("message.record-session.waiting_for_preview_task"));
        preview::Request request;
        request.origin = preview::AssetOrigin{*selected_ref};
        request.previewer_id = data ? "builtin.preview.data" : "builtin.preview.record";
        request.configuration = parameters.configuration(request.previewer_id);
        qcodex::preview::Session opened_value;
        if (diagnostics::Failure opened_failure;
            !previews.open(*current_installation, std::move(request), opened_value, opened_failure)) {
            is_reading = false;
            text_error_text = ui_text(opened_failure.message);
            if (data) {
                raw_reading = false;
                raw_error = text_error_text;
            }
            complete_notification(observation, {jobs::State::failed, opened_failure}, text_error_text);
            emit changed();
            return;
        }
        auto session = std::move(opened_value);
        record_reads.push_back({session, observation, epoch, data ? std::optional{raw_epoch} : std::nullopt, {}});
        auto &read = record_reads.back();
        read.events = session.ObserveEvents([weak = std::weak_ptr(observation)](const preview::Event &event) {
            if (const auto notice = weak.lock()) {
                if (event.kind == preview::Event::Kind::running) {
                    notice->SetStage(localization::message("message.record-session.preview_task_running"));
                } else if (const auto *progress =
                               event.progress ? std::get_if<asset::StreamProgress>(&*event.progress) : nullptr) {
                    notice->UpdateProgress({progress->phase == asset::StreamPhase::download ? "download" : "cache",
                        progress->current,
                        "bytes",
                        progress->completed,
                        progress->total});
                    observe_stream(notice, 0, localization::message("message.record-session.record_source"), *progress);
                }
            }
        });
        read.terminal = session.task().observe(gui_dispatcher(this), [this](jobs::Snapshot) {
            finish_records();
        });
        observe_job(observation, session.task());
        bind_notification_cancel(observation, [this, session, epoch] {
            session.cancel();
            if (epoch == text_epoch) {
                cancelText();
            }
        });
        emit changed();
    }
    void CatalogController::finish_records() {
        bool changed_state = false;
        for (auto it = record_reads.begin(); it != record_reads.end();) {
            auto &read = *it;
            if (!read.session.task().ready()) {
                ++it;
                continue;
            }
            const auto status = read.session.status();
            const bool current = read.epoch == text_epoch && !closing;
            const bool publish_raw = read.raw_generation == raw_epoch && !closing;
            auto failure = read.error;
            auto task_failure = read.failure;
            if (!task_failure) {
                task_failure = read.session.error();
            }
            jobs::State outcome = jobs::State::cancelled;
            if ((status == preview::Status::ready || status == preview::Status::partial) && failure.isEmpty()) {
                outcome = jobs::State::succeeded;
                if (current) {
                    std::shared_ptr<TextPreview> prepared_value;
                    diagnostics::Failure prepared_failure;
                    const bool prepared = [&]() -> bool {
                        auto snapshot = read.session.snapshot();
                        if (!snapshot) {
                            prepared_failure = diagnostics::Failure{"invalid_preview",
                                localization::message("message.record-session.record_session_has_no_snapshot")};
                            return false;
                        }
                        auto source = std::get<std::shared_ptr<const asset::SourceRecord>>(snapshot->source);
                        if (!source->lease->verify(prepared_failure)) {
                            return false;
                        }
                        if (snapshot->view_id == "builtin.view.data") {
                            if (publish_raw) {
                                data_preview.show(std::move(source), QString::fromStdString(snapshot->display_name));
                            }
                            return true;
                        }

                        auto view = std::make_shared<TextPreview>();
                        view->lease = source->lease;
                        view->source = source;
                        view->value = QString::fromStdString(snapshot->display_text);
                        // Retire the UTF-8 view only after preparing its QString owner.
                        read.session.close();
                        snapshot.reset();
                        if (!view->lease->verify(prepared_failure)) {
                            return false;
                        }

                        prepared_value = std::move(view);
                        return true;
                    }();
                    if (prepared) {
                        if (prepared_value) {
                            text_preview = std::move(prepared_value);
                            is_text_loaded = true;
                        }
                    } else {
                        task_failure = prepared_failure;
                        failure = ui_text(prepared_failure.message);
                        outcome = prepared_failure.kind == diagnostics::FailureKind::cancelled ? jobs::State::cancelled
                                                                                               : jobs::State::failed;
                    }
                }
            } else if (status == preview::Status::failed || status == preview::Status::stale || !failure.isEmpty()) {
                outcome = jobs::State::failed;
                if (const auto error = read.session.error()) {
                    task_failure = *error;
                    if (failure.isEmpty()) {
                        failure = QString::fromStdString(error->code) + QStringLiteral(": ") + ui_text(error->message);
                    }
                }
            }
            if (current) {
                is_reading = false;
                text_error_text = failure;
                changed_state = true;
            }
            if (publish_raw) {
                raw_reading = false;
                raw_error = failure;
                changed_state = true;
            }
            complete_notification(read.observation,
                {outcome, task_failure},
                !current && outcome == jobs::State::succeeded
                    ? qcodex::desktop::ui_message("message.catalog-controller.result_expired_it_was_not_published")
                    : failure);
            read.session.close();
            it = record_reads.erase(it);
        }
        if (changed_state) {
            emit changed();
        }
    }
} // namespace qcodex::desktop
