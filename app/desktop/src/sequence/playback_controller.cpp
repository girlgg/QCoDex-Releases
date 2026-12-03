#include <qcodex/application/sequences.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "animation/event_rows.hpp"
#include "playback_controller.hpp"
#include "scene_preview.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/sequences/library.hpp>
#include <qcodex/sequences/timeline.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <QMetaObject>
#include <QQuaternion>
#include <QVector3D>
#include <algorithm>
#include <climits>
#include <numeric>
#include <cmath>
#include <limits>
#include <map>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/render/camera.hpp>

namespace qcodex::desktop {
    struct SequencePlaybackController::Cache : application::PreparedSequence {
        std::map<const asset::SourceReceipt *, PreparedGeometryPreview> parts;
        PreparedGeometryPreview geometry;
    };
    SequencePlaybackController::SequencePlaybackController(const sources::Library &games,
        const catalog::Service &catalog,
        const preview::Service &previews,
        jobs::Executor &jobs,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        std::shared_ptr<const materials::Compiler> compiler,
        QObject *parent)
        : QObject(parent), games(games), catalog(catalog), jobs(jobs), compiler(std::move(compiler)),
          characters(characters), weapons(weapons), previews(previews), preview_geometry(this),
          names(previews, jobs, this, [this](std::shared_ptr<const PreviewNames> value, UiText error) {
              names_error = std::move(error);
              if (value) {
                  if (diagnostics::Failure published_failure;
                      !preview_geometry.publish_names(std::move(value), published_failure)) {
                      names_error = ui_text(published_failure.message);
                  }
              }
              emit changed();
          }) {
        timer.setInterval(8);
        connect(&timer, &QTimer::timeout, this, &SequencePlaybackController::poll);
    }
    SequencePlaybackController::~SequencePlaybackController() {
        stop_sound();
        names.shutdown();
        ++this->epoch;
        for (const auto &task : pending) {
            task.cancel();
        }
        for (const auto &task : pending) {
            task.wait();
        }
        worker.reset();
    }
    double SequencePlaybackController::duration() const {
        return this->project ? sequence::duration(*this->project) : 5;
    }
    const asset::SourceAnimation *SequencePlaybackController::clip_source(const sequence::Clip &clip) const {
        if (!cache || !project || cache->identity != project->identity || cache->registration != project->resource_id) {
            return nullptr;
        }
        const auto found = cache->animations.find(clip.animation);
        if (found == cache->animations.end() || !found->second) {
            return nullptr;
        }
        const auto &source = *found->second;
        return source.identity == project->identity && source.asset.asset_id == clip.animation &&
                source.input_sha256 == clip.content_revision
            ? &source
            : nullptr;
    }
    UiText SequencePlaybackController::clip_info(const sequence::Clip &clip) const {
        if (const auto *source = clip_source(clip)) {
            const auto &doc = source->data.animation;
            return qcodex::desktop::ui_message("message.playback-controller.frames_event_markers_weight_keyframes",
                {doc.numframes,
                    doc.events.size(),
                    clip.weight_keys.size(),
                    doc.capabilities.track_block
                        ? qcodex::desktop::ui_message("message.playback-controller.scalar_channels_are_view_only")
                        : QString{}});
        }
        return qcodex::desktop::ui_message("message.playback-controller.animation_not_loaded");
    }
    QVariantList SequencePlaybackController::clipEvents(const QString &clip_id) const {
        QVariantList result;
        if (!project || !playback) {
            return result;
        }
        const auto clip = std::ranges::find(project->clips, clip_id.toULongLong(), &sequence::Clip::id);
        if (clip == project->clips.end() || clip->event_sample) {
            return result;
        }
        const auto *source = clip_source(*clip);
        if (!source) {
            return result;
        }
        const auto &doc = source->data.animation;
        for (std::size_t n = 0; n < doc.events.size(); ++n) {
            const auto placement = sequence::place_event(*clip, doc.events[n].seconds, doc.duration_secs());
            if (!placement) {
                continue;
            }
            auto row = animation_event_row(doc, n);
            row["position"] = placement->first;
            row["repeat"] = placement->period;
            row["end"] = placement->end;
            row["clip"] = QString::fromStdString(clip->label);
            row["clipId"] = clip_id;
            row["key"] = clip_id + ":" + QString::number(n);
            result.push_back(row);
        }
        return result;
    }
    QVariantList SequencePlaybackController::sourceEventMarkers(const QString &clip_id) const {
        if (!project || !playback) {
            return {};
        }
        const auto clip = std::ranges::find(project->clips, clip_id.toULongLong(), &sequence::Clip::id);
        const auto *source = clip == project->clips.end() ? nullptr : clip_source(*clip);
        if (!source) {
            return {};
        }
        const auto &doc = source->data.animation;
        std::map<std::string_view, std::size_t> occurrences;
        for (const auto &event : doc.events) {
            if (event.identifier) {
                ++occurrences[*event.identifier];
            }
        }
        QVariantList result;
        for (std::size_t n = 0; n < doc.events.size(); ++n) {
            const auto &event = doc.events[n];
            if (event.identifier && !event.identifier->empty() && occurrences.at(*event.identifier) == 1 &&
                std::isfinite(event.seconds) && event.seconds >= 0 && event.seconds <= doc.duration_secs()) {
                result.push_back(animation_event_row(doc, n));
            }
        }
        return result;
    }
    void SequencePlaybackController::set_project(
        std::optional<sequence::Project> value, float time, std::string project_id, bool clear_sources) {
        ++this->epoch;
        this->task.cancel();
        stop_sound();
        sound_error.clear();
        emit audioChanged();
        timer.stop();
        if (worker) {
            worker->clear();
        }
        is_playing = false;
        this->playback.reset();
        current_bone_trace.reset();
        current_camera.reset();
        evaluated_time.reset();
        emit boneTraceChanged();
        emit frameEvaluated();
        this->project = std::move(value);
        this->project_id = std::move(project_id);
        current_time = float((std::clamp)(double(time), 0., duration()));
        error_text.clear();
        diagnostic_rows.clear();
        if (clear_sources) {
            names.clear();
            names_error.clear();
            cache.reset();
        }
        auto previous_rig = current_editor_scene;
        current_editor_scene.reset();
        if (this->project && cache && cache->identity == this->project->identity &&
            cache->registration == this->project->resource_id) {
            auto geometry = *this->project;
            for (auto &object : geometry.objects) {
                object.placement_keys.clear();
            }
            geometry.clips.clear();
            geometry.tracks.clear();
            geometry.two_bone_ik.clear();
            geometry.camera_keys.clear();
            geometry.camera_scene_space = false;
            std::string canonical_value;
            diagnostics::Failure canonical_failure;
            const bool canonical = sequence::canonical_project(geometry, canonical_value, canonical_failure);
            if (canonical && canonical_value == cache->scene_key) {
                current_editor_scene = cache->scene;
            }
        }
        if (previous_rig != current_editor_scene) {
            emit rigChanged();
        }
        if (!this->project || this->project->objects.empty()) {
            names.clear();
            names_error.clear();
            is_busy = false;
            preview_geometry.publish({});
            status_text = this->project
                ? qcodex::desktop::ui_message("message.playback-controller.add_a_model_to_generate_a_scene")
                : QString{};
            emit changed();
            emit timeChanged();
            return;
        }
        is_busy = true;
        status_text =
            qcodex::desktop::ui_message("message.playback-controller.restoring_project_sources_and_composed_scene");
        if (!scheduled) {
            scheduled = true;
            QTimer::singleShot(0, this, [this] {
                scheduled = false;
                if (is_busy) {
                    prepare();
                }
            });
        }
        emit changed();
        emit timeChanged();
    }
    void SequencePlaybackController::prepare() {
        if (!this->project || this->project->objects.empty()) {
            return;
        }
        const auto project = *this->project;
        const auto project_id = this->project_id;
        const auto epoch = this->epoch;
        auto result = std::make_shared<Cache>();
        auto playback = std::make_shared<std::shared_ptr<const sequence::Playback>>();
        const auto previous = cache;
        const auto compiler = this->compiler;
        std::erase_if(pending, [](const auto &task) {
            return task.ready();
        });
        auto observation = application::Notification::CreateProgress(
            (qcodex::desktop::ui_message("message.playback-controller.restore_animation_project_scene")).value());
        if (diagnostics::Failure admitted_1_failure; ![&]() -> bool {
            qcodex::jobs::TaskHandle read_1_input_value;
            if (!this->jobs.launch(jobs::Lane::backend,
                    [this, project, project_id, epoch, result, playback, previous, compiler, observation](
                        std::stop_token stop) -> tasks::Result<void> {
                qcodex::application::PreparedSequence prepared;
                diagnostics::Failure prepared_failure;
                if (!application::prepare_sequence(this->games,
                        this->catalog,
                        this->previews,
                        this->characters,
                        this->weapons,
                        {project, project_id, epoch},
                        previous.get(),
                        prepared,
                        prepared_failure,
                        stop,
                        [observation](localization::Text value) {
                    observation->SetStage(std::move(value));
                })) {
                    return prepared_failure;
                }
                static_cast<application::PreparedSequence &>(*result) = std::move(prepared);
                *playback = result->playback;
                const bool reuse =
                    previous && previous->identity == project.identity && previous->registration == project.resource_id;
                if (reuse && previous->scene_key == result->scene_key &&
                    previous->playback->visibility_targets == result->playback->visibility_targets) {
                    result->geometry = previous->geometry;
                    result->parts = previous->parts;
                } else {
                    std::vector<std::vector<PreparedGeometryPreview>> parts;
                    parts.reserve(result->scene->sources.size());
                    for (const auto &object : result->scene->sources) {
                        auto &prepared_parts = parts.emplace_back();
                        for (const auto &part : object.model->parts) {
                            const auto identity = part.receipt().get();
                            auto ready = result->parts.find(identity);
                            if (ready == result->parts.end()) {
                                if (reuse && previous->parts.contains(identity)) {
                                    ready = result->parts.emplace(identity, previous->parts.at(identity)).first;
                                } else {
                                    PreparedGeometryPreview value;
                                    diagnostics::Failure geometry_failure;
                                    if (!part.visit([&](const auto &source) {
                                        return GeometryPreview::prepare(
                                            source, *compiler, value, geometry_failure, stop);
                                    })) {
                                        return geometry_failure;
                                    }
                                    ready = result->parts.emplace(identity, std::move(value)).first;
                                }
                            }
                            prepared_parts.push_back(ready->second);
                        }
                    }
                    qcodex::desktop::PreparedGeometryPreview geometry;
                    diagnostics::Failure geometry_failure;
                    if (!prepare_sequence_geometry(*result->scene,
                            parts,
                            result->playback->visibility_targets,
                            geometry,
                            geometry_failure,
                            stop)) {
                        return geometry_failure;
                    }
                    result->geometry = std::move(geometry);
                }

                return {};
            },
                    read_1_input_value,
                    admitted_1_failure,
                    [this, result, playback, epoch, observation, dispatch = gui_dispatcher(this)](
                        const jobs::Outcome &outcome) {
                dispatch([this, result, playback, epoch, observation, outcome] {
                    UiText error;
                    if (outcome.state == jobs::State::failed) {
                        error = task_error(outcome);
                    }
                    complete_notification(observation, outcome, error);
                    if (epoch != this->epoch) {
                        return;
                    }
                    is_busy = false;
                    if (outcome.state == jobs::State::succeeded && *playback) {
                        diagnostics::Failure prepared_1_failure;
                        bool prepared_1 = [&]() -> bool {
                            if (!result->scene->verify(prepared_1_failure)) {
                                return false;
                            }

                            for (const auto &[key, source] : result->animations) {
                                if (!source->lease->verify(prepared_1_failure)) {
                                    return false;
                                }
                            }
                            if (diagnostics::Failure sound_failure; !result->audio.verify(sound_failure)) {
                                result->audio = {};
                                result->audio.issue = sound_failure.message;
                            }
                            if (!worker) {
                                worker = std::make_unique<SequenceWorker>();
                            }
                            cache = result;
                            sound_error = ui_text(cache->audio.issue);
                            emit audioChanged();
                            this->playback = *playback;
                            const bool rig_changed = current_editor_scene != result->scene;
                            current_editor_scene = result->scene;
                            if (rig_changed) {
                                emit rigChanged();
                            }
                            if (preview_geometry.scene() != result->geometry.scene) {
                                preview_geometry.publish(result->geometry);
                            }
                            preview_geometry.set_sequence_playback(this->playback);
                            names_error.clear();
                            names.set_origin(cache->installation, cache->scene);
                            diagnostic_rows.clear();
                            for (const auto &d : this->playback->diagnostics) {
                                diagnostic_rows.push_back(ui_text(d.code + ": " + d.message));
                            }
                            status_text = qcodex::desktop::ui_message("message.playback-controller.objects_bound_clips",
                                {this->project->objects.size(), this->playback->clips.size()});
                            submit();
                            return true;
                        }();
                        if (!prepared_1) {
                            const auto &e = prepared_1_failure;
                            error = ui_text(e.message);
                        }

                    } else if (outcome.state == jobs::State::cancelled) {
                        status_text =
                            qcodex::desktop::ui_message("message.playback-controller.scene_restoration_cancelled");
                    }
                    error_text = error;
                    if (!error.isEmpty()) {
                        status_text = qcodex::desktop::ui_message(
                            "message.playback-controller.scene_restoration_failed_the_last_prepared_reference_scene_remains_visible");
                    }
                    emit changed();
                }, [](diagnostics::Failure) {
                });
            })) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            this->task = std::move(read_1);
            pending.push_back(this->task);
            observe_job(observation, this->task);
            bind_notification_cancel(observation, [task = this->task] {
                task.cancel();
            });

            return true;
        }()) {
            const auto &e = admitted_1_failure;
            is_busy = false;
            error_text = ui_text(e.message);
            complete_notification(observation, task_failure(e), error_text);
            emit changed();
        }
    }
    void SequencePlaybackController::submit() {
        if (!worker || !this->playback) {
            return;
        }
        worker->submit({++this->revision,
            this->playback,
            current_time,
            is_playing,
            loop_enabled,
            inspected_bone,
            sound_rate ? sound_cursor : nullptr,
            sound_rate,
            camera_choice.isEmpty() ? std::nullopt : camera_index()});
        timer.start();
    }
    void SequencePlaybackController::poll() {
        if (sound_output && sound_cursor) {
            if (auto error = sound_output->poll_error()) {
                stop_sound(true);
                sound_error = ui_text(error->message);
                emit audioChanged();
                if (is_playing) {
                    submit();
                }
            } else if (!sound_rate && sound_cursor->ended.load(std::memory_order_acquire)) {
                stop_sound();
                if (!is_playing) {
                    timer.stop();
                }
            }
        }
        if (!worker) {
            return;
        }
        auto result = worker->take();
        if (!result || result->revision != this->revision || !this->playback) {
            return;
        }
        current_time = result->time;
        is_playing = result->playing;
        if (!is_playing) {
            if (sound_rate) {
                stop_sound();
            }
            if (!sound_cursor) {
                timer.stop();
            }
        }
        if (result->pose) {
            preview_geometry.publish_pose(result->pose, {});
            current_bone_trace = std::move(result->bone_trace);
            current_camera = result->camera;
            evaluated_time = result->time;
            emit boneTraceChanged();
            emit frameEvaluated();
        }
        if (!result->error.empty()) {
            error_text = ui_text(result->error);
            emit changed();
        }
        emit timeChanged();
    }
    void SequencePlaybackController::reload() {
        set_project(this->project, current_time, this->project_id, true);
    }
    void SequencePlaybackController::cancel() {
        names.cancel();
        ++this->epoch;
        this->task.cancel();
        timer.stop();
        stop_sound();
        is_busy = false;
        is_playing = false;
        if (worker) {
            worker->clear();
        }
        emit changed();
        emit timeChanged();
    }
    void SequencePlaybackController::seek(double value) {
        if (!std::isfinite(value)) {
            return;
        }
        stop_sound();
        is_playing = false;
        current_time = float((std::clamp)(value, 0., duration()));
        submit();
        emit timeChanged();
    }
    void SequencePlaybackController::togglePlay() {
        if (!ready() || is_busy || !visible) {
            return;
        }
        if (!is_playing && current_time >= duration()) {
            current_time = 0;
        }
        is_playing = !is_playing;
        if (is_playing) {
            start_sound();
        } else {
            stop_sound(true);
        }
        submit();
        emit timeChanged();
    }
    void SequencePlaybackController::rewind() {
        stop_sound();
        is_playing = false;
        current_time = 0;
        submit();
        emit timeChanged();
    }
    void SequencePlaybackController::setVisible(bool value) {
        visible = value;
        if (!value) {
            stop_sound(true);
        }
        if (!value && is_playing) {
            is_playing = false;
            submit();
            emit timeChanged();
        }
    }
    void SequencePlaybackController::inspectBone(int bone) {
        const auto requested =
            bone < 0 ? std::optional<std::uint32_t>{} : std::optional<std::uint32_t>{static_cast<std::uint32_t>(bone)};
        if (requested == inspected_bone) {
            return;
        }
        inspected_bone = requested;
        current_bone_trace.reset();
        emit boneTraceChanged();
        submit();
    }
    QVariantMap SequencePlaybackController::camera_pose() const {
        const auto scene = preview_geometry.scene();
        if (camera_choice.isEmpty() || !current_camera || !scene) {
            return {};
        }
        const auto p = render::transform_point(scene->display_model, current_camera->translation);
        const auto &q = current_camera->rotation;
        // FF25 tag_camera 的原生观察方向转换到视口的 -Z 前向、+Y 向上。
        const auto rotation = QQuaternion(q[3], q[0], q[1], q[2]) * QQuaternion(.5f, .5f, -.5f, -.5f);
        return {{"position", QVariant::fromValue(QVector3D(p[0], p[1], p[2]))},
            {"rotation", QVariant::fromValue(rotation)}};
    }
    std::optional<std::uint32_t> SequencePlaybackController::camera_index() const {
        if (!current_editor_scene) {
            return {};
        }
        constexpr std::string_view tag_camera = "63fb05c1549234a3";
        const auto &bones = current_editor_scene->skeleton.bones;
        const auto bone = std::ranges::find(bones, tag_camera, &asset::Bone::identifier);
        if (bone == bones.end() || std::ranges::count(bones, tag_camera, &asset::Bone::identifier) != 1) {
            return {};
        }
        return static_cast<std::uint32_t>(bone - bones.begin());
    }
    QStringList SequencePlaybackController::camera_bones() const {
        return camera_index() ? QStringList{QStringLiteral("tag_camera")} : QStringList{};
    }
    void SequencePlaybackController::setCameraBone(const QString &value) {
        if (value == camera_choice || (!value.isEmpty() && !camera_bones().contains(value))) {
            return;
        }
        camera_choice = value;
        current_camera.reset();
        emit cameraBoneChanged();
        emit frameEvaluated();
        submit();
    }
    bool SequencePlaybackController::camera_position_in_scene(asset::Vec3 &position) const {
        const auto scene = preview_geometry.scene();
        if (!scene) {
            return false;
        }
        const auto &display = scene->display_model;
        for (std::size_t axis = 0; axis < position.size(); ++axis) {
            position[axis] = (position[axis] - display[12 + axis]) / display[axis * 5];
        }
        return std::ranges::all_of(position, [](float value) {
            return std::isfinite(value);
        });
    }
    QVariantMap SequencePlaybackController::bone_trace() const {
        if (!current_bone_trace) {
            return {};
        }
        const auto numbers = [](const auto &value) {
            QVariantList result;
            for (const auto component : value) {
                result.push_back(component);
            }
            return result;
        };
        const auto transform = [&](const auto &value) {
            return QVariantMap{{"translation", numbers(value.translation)}, {"rotation", numbers(value.rotation)}};
        };
        QVariantList steps;
        for (const auto &layer : current_bone_trace->layers) {
            if (layer.samples.empty() && !layer.branch_output) {
                continue;
            }
            QVariantList curves;
            for (const auto &curve : layer.samples) {
                QVariantMap channels;
                channels["zeroRotation"] = curve.classification == asset::AnimCurveClass::zero_rot;
                if (curve.rotation) {
                    channels["rotation"] = numbers(*curve.rotation);
                }
                if (curve.translation) {
                    channels["target"] = numbers(curve.translation->target);
                    channels["additive"] = numbers(curve.translation->additive);
                }
                curves.push_back(channels);
            }
            QVariantMap step{{"clip", QString::number(layer.clip_id)},
                {"track", QString::number(layer.track_id)},
                {"sourceFrame", layer.source_frame},
                {"weight", layer.weight},
                {"samples", curves},
                {"before", transform(layer.before)},
                {"after", transform(layer.after)}};
            if (layer.branch_output) {
                step["branch"] = transform(*layer.branch_output);
                step["translationWeight"] = layer.translation_weight;
            }
            steps.push_back(step);
        }
        QVariantList ik;
        for (const auto &step : current_bone_trace->ik) {
            ik.push_back(QVariantMap{{"beforeWorld", transform(step.before_world)},
                {"targetWorld", transform(step.target_world)},
                {"weight", step.weight},
                {"targetWeights", numbers(step.target_weights)}});
        }
        const auto *pose = preview_geometry.pose().get();
        bool hidden = false;
        if (pose && playback && !pose->hidden_bones.empty()) {
            auto bone = inspected_bone;
            const auto &parents = playback->scene->bone_parents;
            while (bone && *bone < parents.size()) {
                if (std::ranges::binary_search(pose->hidden_bones, *bone)) {
                    hidden = true;
                    break;
                }
                bone = parents[*bone];
            }
        }
        return {{"layers", steps},
            {"ik", ik},
            {"geometryHidden", hidden},
            {"finalLocal", transform(current_bone_trace->final_local)},
            {"finalWorld", transform(current_bone_trace->final_world)}};
    }
    void SequencePlaybackController::setLooping(bool value) {
        if (loop_enabled == value) {
            return;
        }
        loop_enabled = value;
        if (is_playing && sound_rate) {
            stop_sound(true);
            start_sound();
        }
        submit();
        emit timeChanged();
    }

    int SequencePlaybackController::audio_occurrences() const {
        return playback && cache ? int(std::min<std::size_t>(cache->audio.occurrences, INT_MAX)) : 0;
    }

    double SequencePlaybackController::audio_frame() const {
        return sound_rate && sound_cursor ? double(sound_cursor->frame.load(std::memory_order_acquire)) : -1.;
    }

    QVariantMap SequencePlaybackController::eventAudio(const QString &clip_id, int index) const {
        if (!playback || !cache || index < 0) {
            return {};
        }
        const auto found = cache->audio.events.find({clip_id.toULongLong(), std::size_t(index)});
        if (found == cache->audio.events.end()) {
            return {};
        }
        const auto &row = found->second;
        const auto *decoded = row.source ? std::get_if<asset::AudioDecoded>(&row.source->data) : nullptr;
        return {{"alias", QString::fromStdString(row.alias)},
            {"name", QString::fromStdString(row.name)},
            {"source",
                row.source ? QString::fromStdWString(row.source->asset.source_path.filename().wstring()) : QString{}},
            {"key", row.source ? QString::fromStdString(row.source->asset.native_key.value_or("")) : QString{}},
            {"assetId", row.source ? QString::fromStdString(row.source->asset.asset_id) : QString{}},
            {"bank", row.bank ? QString::fromStdString(row.bank->native_key.value_or("")) : QString{}},
            {"bankSource", row.bank ? QString::fromStdWString(row.bank->source_path.filename().wstring()) : QString{}},
            {"audition", decoded && decoded->audio.view().frames() != 0},
            {"overridden", row.overridden},
            {"issue", ui_text(row.issue)}};
    }

    void SequencePlaybackController::auditionAudio(const QString &clip_id, int index) {
        if (!visible || !playback || !cache || index < 0) {
            return;
        }
        const auto found = cache->audio.events.find({clip_id.toULongLong(), std::size_t(index)});
        if (found == cache->audio.events.end() || !found->second.source) {
            return;
        }
        const auto &source = found->second.source;
        const auto *decoded = std::get_if<asset::AudioDecoded>(&source->data);
        if (!decoded || decoded->audio.view().frames() == 0) {
            return;
        }
        diagnostics::Failure failure;
        if (!cache->audio.verify(failure)) {
            sound_error = ui_text(failure.message);
            emit audioChanged();
            return;
        }
        stop_sound(true);
        is_playing = false;
        submit();
        play_sound(std::shared_ptr<const audio::Pcm16>(source, &decoded->audio), 0, false);
        emit timeChanged();
    }

    void SequencePlaybackController::setAudioEnabled(bool enabled) {
        if (sound_enabled == enabled) {
            return;
        }
        sound_enabled = enabled;
        stop_sound(true);
        if (is_playing) {
            start_sound();
            submit();
        }
        emit audioChanged();
        emit timeChanged();
    }

    void SequencePlaybackController::setAudioVolume(double volume) {
        if (std::isfinite(volume)) {
            sound_volume = float(std::clamp(volume, 0., 1.));
            if (sound_output) {
                sound_output->set_gain(sound_volume);
            }
            emit audioChanged();
        }
    }

    bool SequencePlaybackController::play_sound(std::shared_ptr<const audio::Pcm16> pcm, std::size_t first, bool loop) {
        diagnostics::Failure failure;
        auto cursor = std::make_shared<audio::Cursor>();
        if (sound_output && !sound_output->alive()) {
            sound_output.reset();
        }
        if (sound_output || audio::Output::open(sound_output, failure)) {
            sound_output->set_gain(sound_volume);
            sound_output->set_loop(loop);
            const auto frames = pcm->view().frames();
            if (sound_output->play(std::move(pcm), first, {0, frames}, cursor, failure)) {
                sound_cursor = std::move(cursor);
                sound_error.clear();
                emit audioChanged();
                timer.start();
                return true;
            }
        }
        sound_error = ui_text(failure.message);
        emit audioChanged();
        return false;
    }

    void SequencePlaybackController::start_sound() {
        stop_sound();
        if (!sound_enabled || !cache || !cache->audio.mix) {
            return;
        }
        diagnostics::Failure failure;
        if (!cache->audio.verify(failure)) {
            sound_error = ui_text(failure.message);
            emit audioChanged();
            return;
        }
        const auto &mix = cache->audio.mix;
        const auto first =
            std::min(mix->view().frames() - 1, std::size_t(std::llround(double(current_time) * mix->sample_rate)));
        if (play_sound(mix, first, loop_enabled)) {
            sound_rate = mix->sample_rate;
        }
    }

    void SequencePlaybackController::stop_sound(bool capture_time) {
        if (capture_time && sound_rate && sound_cursor) {
            current_time = std::min(float(duration()), float(audio_frame() / sound_rate));
        }
        if (sound_output && sound_cursor) {
            sound_output->stop();
        }
        sound_cursor.reset();
        sound_rate = 0;
    }
} // namespace qcodex::desktop
