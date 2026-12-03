#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include "animation_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <QMetaObject>
#include <algorithm>
#include <cmath>
#include <qcodex/preview/rendering.hpp>

namespace qcodex::desktop {
    namespace {
        constexpr std::array speeds = {.25f, .5f, 1.f, 2.f};
        constexpr std::array modes = {asset::AnimPlaybackMode::additive,
            asset::AnimPlaybackMode::lerp_to_target,
            asset::AnimPlaybackMode::relative_rotation};
        UiText failure(const jobs::Outcome &outcome) {
            return task_error(
                outcome, qcodex::desktop::ui_message("message.animation-controller.animation_operation_failed"));
        }
    } // namespace
    AnimationController::AnimationController(const preview::Service &previews, jobs::Executor &jobs, QObject *parent)
        : QObject(parent), jobs(jobs), loader(previews, jobs, this),
          names(previews,
              jobs,
              this,
              [this](std::shared_ptr<const PreviewNames> value, UiText error) {
                  names_error = std::move(error);
                  if (value && this->source && !value->sources.empty() &&
                      value->source->sources[0].asset == this->source->asset) {
                      names_view = std::move(value);
                      display_name = names_view->sources[0].name;
                      if (requested_ref == this->source->asset) {
                          requested_name = display_name;
                      }
                  }
                  emit changed();
              }),
          preview_geometry(this) {
        timer.setInterval(8);
        connect(&timer, &QTimer::timeout, this, &AnimationController::tick);
    }
    AnimationController::~AnimationController() {
        names.shutdown();
        timer.stop();
        loader.shutdown();
        worker.reset();
    }
    UiText AnimationController::info() const {
        if (!this->source) {
            return {};
        }
        const auto &doc = this->source->data.animation;
        return qcodex::desktop::ui_message("message.animation-controller.frames_fps_seconds_curves_events",
            {doc.numframes, doc.framerate, doc.duration_secs(), doc.curves.size(), doc.events.size()});
    }
    UiText AnimationController::status() const {
        auto text = binding_status;
        if (!bounds_note.isEmpty()) {
            text += "\n" + bounds_note;
        }
        if (!skin_note.isEmpty()) {
            text += "\n" + skin_note;
        }
        return text;
    }
    UiTextList AnimationController::diagnostics() const {
        UiTextList out;
        if (this->source) {
            for (const auto &d : this->source->data.animation.diagnostics) {
                out.push_back(ui_text(d.code + ": " + d.message));
            }
            for (const auto &d : this->source->data.animation.capabilities.unsupported) {
                out.push_back(ui_text(d.feature + ": " + d.reason));
            }
        }
        if (this->binding) {
            for (const auto &d : this->binding->misses) {
                out.push_back(ui_text(d.code + ": " + d.message));
            }
        }
        return out;
    }
    void AnimationController::open(source::SourceContext installation,
        asset::AssetRef ref,
        QString name,
        bool force,
        preview::Configuration configuration) {
        emit openRequested();
        if (!force && requested_ref == ref && requested_configuration == configuration &&
            (is_busy || this->source && this->source->asset == ref)) {
            return;
        }
        cancel();
        pause();
        requested_installation = installation;
        requested_ref = ref;
        requested_name = name;

        requested_configuration = configuration;
        is_busy = true;
        error_text.clear();
        const auto epoch = ++load_epoch;
        auto observation = application::Notification::CreateProgress(
            (qcodex::desktop::ui_message("message.animation-controller.open_animation", {name})).value());
        load_observation = observation;
        preview::Request request;
        request.origin = preview::AssetOrigin{ref};
        request.previewer_id = "builtin.preview.animation";
        request.configuration = std::move(configuration);

        if (diagnostics::Failure prepared_3_failure; ![&]() -> bool {
            PreviewLoad read_1_input_value;
            if (!loader.submit<std::shared_ptr<const asset::SourceAnimation>>(installation,
                    std::move(request),
                    observation,
                    [](const PreviewInput &input,
                        std::shared_ptr<const asset::SourceAnimation> &output,
                        diagnostics::Failure &failure,
                        std::stop_token) -> bool {
                output = std::get<std::shared_ptr<const asset::SourceAnimation>>(input.source);
                return true;
            },
                    [this, installation, name, epoch, observation](
                        tasks::Result<std::shared_ptr<const asset::SourceAnimation>> value) {
                const auto outcome = value ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(value.error());
                auto result = value ? std::optional(std::move(value).value()) : std::nullopt;
                auto terminal = outcome;
                UiText failed;
                if (epoch == load_epoch) {
                    is_busy = false;
                    if (outcome.state == jobs::State::succeeded && *result) {
                        diagnostics::Failure prepared_2_failure;
                        bool prepared_2 = [&]() -> bool {
                            if (!(*result)->lease->verify(prepared_2_failure)) {
                                return false;
                            }

                            this->source = std::move(*result);
                            this->installation = installation;

                            display_name = name;
                            names_error.clear();
                            names.set_origin(installation, this->source);
                            current_frame = last_frame = 0;
                            preview_first = 0;
                            preview_last = float(length());
                            use_preview_range = false;
                            binding_error.clear();
                            pose_error.clear();
                            is_playing = false;
                            this->binding.reset();
                            ++this->generation;
                            if (worker) {
                                worker->clear();
                            }
                            bounds_note.clear();
                            skin_note.clear();
                            active_event_rows.clear();
                            rebuild_events();
                            preview_geometry.publish_pose({}, {});
                            preview_geometry.set_frame_evaluator({});
                            binding_status = "请在模型配置页选择并应用模型配置";
                            if (!bind(prepared_2_failure)) {
                                binding_error = ui_text(prepared_2_failure.message);
                            }
                            timer.start();
                            emit frameChanged();
                            return true;
                        }();
                        if (!prepared_2) {
                            const auto &e = prepared_2_failure;
                            terminal = task_failure(e);
                            failed = ui_text(e.message);
                        }

                    } else if (outcome.state != jobs::State::cancelled) {
                        failed = failure(outcome);
                    }
                    error_text = failed;
                }
                if (epoch == load_epoch && outcome.state == jobs::State::succeeded && !failed.isEmpty()) {
                    complete_notification(observation, terminal, failed);
                } else {
                    complete_notification(observation,
                        terminal,
                        epoch != load_epoch
                            ? qcodex::desktop::ui_message(
                                  "message.animation-controller.request_expired_result_was_not_published")
                            : QString{});
                }
                emit changed();
            },
                    read_1_input_value,
                    prepared_3_failure,
                    load_task)) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            load_task = std::move(read_1);
            observe_job(observation, load_task.task());
            bind_notification_cancel(observation, [this, epoch, job = load_task] {
                job.cancel();
                if (epoch == load_epoch) {
                    cancel();
                }
            });
            return true;
        }()) {
            const auto &e = prepared_3_failure;
            is_busy = false;
            error_text = ui_text(e.message);
            complete_notification(observation, task_failure(e), error_text);
        }

        emit changed();
    }
    void AnimationController::reload() {
        if (requested_installation && requested_ref) {
            open(*requested_installation, *requested_ref, requested_name, true, requested_configuration);
        }
    }
    void AnimationController::cancel() {
        names.cancel();
        if (is_busy) {
            ++load_epoch;
            load_task.cancel();
            is_busy = false;
            if (load_observation) {
                load_observation->RequestCancel();
            }
            error_text = qcodex::desktop::ui_message("message.animation-controller.animation_reading_cancelled");
        }
        emit changed();
    }
    void AnimationController::clear() {
        names.clear();
        names_view.reset();
        names_error.clear();
        cancel();
        load_task.close();
        is_playing = false;
        ++this->generation;
        if (worker) {
            worker->clear();
        }
        timer.stop();
        this->source.reset();
        this->binding.reset();
        preview_first = preview_last = 0;
        use_preview_range = false;
        binding_error.clear();
        pose_error.clear();
        this->installation.reset();
        requested_installation.reset();
        requested_ref.reset();
        preview_geometry.publish(configured_geometry);
        display_name.clear();
        requested_name.clear();
        binding_status.clear();
        bounds_note.clear();
        skin_note.clear();
        error_text.clear();
        current_frame = last_frame = 0;
        event_rows.clear();
        active_event_rows.clear();
        emit changed();
        emit frameChanged();
    }
    void AnimationController::suspend() {
        cancel();
        pause();
    }
    void AnimationController::use_configuration(std::shared_ptr<const composition::ModelDocument> value,
        PreparedGeometryPreview geometry,
        std::optional<std::size_t> scope,
        asset::AnimPlaybackMode mode) {
        pause();
        diagnostics::Failure failure;
        if (!value || !value->verify(failure)) {
            error_text = failure.code.empty() ? UiText("模型配置尚未就绪") : ui_text(failure.message);
            emit changed();
            return;
        }
        const bool same_configuration = model && model->logical_key == value->logical_key;
        const bool same_geometry =
            configured_geometry.scene == geometry.scene && configured_geometry.geometry == geometry.geometry;
        model = std::move(value);
        configured_geometry = std::move(geometry);
        if (!same_configuration) {
            configured_scope = scope ? std::optional(std::to_string(*scope)) : std::nullopt;
            selected_mode_index = static_cast<int>(mode);
        } else if (configured_scope && std::ranges::none_of(model->scopes, [&](const auto &row) {
            return row.id == *configured_scope;
        })) {
            configured_scope.reset();
        }
        selected_model_name = QString::fromStdString(model->name);
        if (!same_geometry) {
            preview_geometry.publish(configured_geometry);
        } else {
            preview_geometry.publish_composition_names({{"name", selected_model_name}});
        }
        rebind();
    }
    void AnimationController::rebind() {
        is_playing = false;
        binding.reset();
        ++generation;
        if (worker) {
            worker->clear();
        }
        binding_error.clear();
        pose_error.clear();
        bounds_note.clear();
        skin_note.clear();
        active_event_rows.clear();
        binding_status.clear();
        preview_geometry.publish_pose({}, {});
        preview_geometry.set_frame_evaluator({});
        diagnostics::Failure failure;
        if (!bind(failure)) {
            binding_error = ui_text(failure.message);
        }
        emit changed();
        emit frameChanged();
    }
    bool AnimationController::bind(diagnostics::Failure &operation_failure) {
        if (!this->model || !this->source) {
            return true;
        }
        if (!model->verify(operation_failure)) {
            return false;
        }
        if (!model->skeleton || !model->skeleton->bind_pose_verified || model->identity != source->identity) {
            operation_failure = {"configuration_identity_mismatch", "当前模型配置与动画的来源或骨架不匹配"};
            return false;
        }
        const auto &document = source->data.animation;
        animation::Binding candidate;
        if (configured_scope) {
            const auto found = std::ranges::find(model->scopes, *configured_scope, &composition::AnimationScope::id);
            if (found == model->scopes.end()) {
                operation_failure = {"configuration_scope_missing", "模型配置没有所选动画作用范围"};
                return false;
            }
            candidate = animation::bind_scope(document, *model->skeleton, found->bones);
        } else {
            candidate = animation::bind(document, *model->skeleton);
        }
        if (std::ranges::find(document.capabilities.playback_modes, modes[selected_mode_index]) ==
            document.capabilities.playback_modes.end()) {
            operation_failure = {"animation_mode_unavailable", "该动画尚未声明当前应用方式，不能播放此分支"};
            return false;
        }
        if (!document.curves.empty() && !candidate.identifier_hits) {
            operation_failure = {
                "configuration_animation_unbound", "动画骨骼未能唯一匹配当前模型配置，请检查模型或动画作用范围"};
            return false;
        }
        this->binding = std::make_shared<const animation::Binding>(std::move(candidate));
        binding_status = qcodex::desktop::ui_message(
            "message.animation-controller.bones_matched_curves_unbound_curves_bind_pose_preserved",
            {this->model->skeleton->bones.size(), this->binding->identifier_hits, this->binding->misses.size()});
        ++this->generation;
        bounds_note.clear();
        skin_note.clear();
        last_frame = current_frame;
        submit();
        return true;
    }
    void AnimationController::submit() {
        if (!this->binding || !this->source || !this->model) {
            return;
        }
        if (!worker) {
            try {
                worker = std::make_unique<PoseWorker>(this->jobs);
            } catch (const std::system_error &e) {
                is_playing = false;
                this->binding.reset();
                binding_status = qcodex::desktop::ui_message(
                    "message.animation-controller.the_pose_worker_is_unavailable_playback_cannot_start");
                error_text = QString::fromStdString(e.what());
                emit changed();
                emit frameChanged();
                return;
            }
        }
        PoseRequest request;
        request.generation = this->generation;
        request.revision = ++this->revision;
        request.animation = this->source;
        request.model = this->model;
        request.binding = this->binding;
        request.frame = std::clamp(current_frame, 0.f, float(length()));
        request.range_first = first_frame();
        request.range_last = last_play_frame();
        request.play_end = use_preview_range ? request.range_last +
                (source->data.animation.frame_domain == asset::AnimFrameDomain::frame_count ? 1.f : 0.f)
                                             : float(source->data.animation.numframes);
        request.playing = is_playing && visible;
        request.speed = speeds[std::size_t(selected_speed_index)];
        request.looping = loop_enabled;
        request.mode = modes[std::size_t(selected_mode_index)];
        preview_geometry.set_frame_evaluator(
            [model = request.model, source = request.animation, binding = request.binding, mode = request.mode](
                double time,
                std::shared_ptr<const preview::GeometryPose> &operation_output,
                diagnostics::Failure &operation_failure) {
            return preview::evaluate_model_pose(
                *model, *source, *binding, mode, time, operation_output, operation_failure);
        },
            [model = request.model, source = request.animation](diagnostics::Failure &operation_failure) -> bool {
            if (!model->verify(operation_failure)) {
                return false;
            }

            return source->lease->verify(operation_failure);
        });
        worker->submit(std::move(request));
        if (!timer.isActive()) {
            timer.start();
        }
    }
    void AnimationController::togglePlay() {
        if (is_playing) {
            pause();
            return;
        }
        if (!can_play()) {
            return;
        }
        emit previewRequested();
        if (!visible) {
            return;
        }
        if (current_frame < first_frame() || current_frame >= last_play_frame()) {
            current_frame = first_frame();
        }
        is_playing = true;
        active_event_rows.clear();
        submit();
        emit frameChanged();
    }
    void AnimationController::pause() {
        if (is_playing) {
            is_playing = false;
            submit();
            active_event_rows.clear();
            emit frameChanged();
        }
    }
    void AnimationController::rewind() {
        seek(first_frame());
    }
    void AnimationController::jumpEnd() {
        seek(last_play_frame());
    }
    void AnimationController::step(int direction) {
        seek(direction > 0 ? std::floor(current_frame) + 1 : std::ceil(current_frame) - 1);
    }
    void AnimationController::seek(double value) {
        if (!ready() || busy() || !std::isfinite(value)) {
            return;
        }
        is_playing = false;
        current_frame = float(std::clamp(value, 0., length()));
        last_frame = current_frame;
        active_event_rows.clear();
        submit();
        emit frameChanged();
    }
    void AnimationController::setSpeed(int index) {
        if (index < 0 || index >= int(speeds.size())) {
            return;
        }
        selected_speed_index = index;
        submit();
        emit changed();
    }
    void AnimationController::setMode(int index) {
        if (index < 0 || index >= int(modes.size()) || index == selected_mode_index) {
            return;
        }
        if (source &&
            std::ranges::find(source->data.animation.capabilities.playback_modes, modes[std::size_t(index)]) ==
                source->data.animation.capabilities.playback_modes.end()) {
            return;
        }
        selected_mode_index = index;
        rebind();
    }
    void AnimationController::setLoop(bool value) {
        loop_enabled = value;
        submit();
        emit changed();
    }
    void AnimationController::setVisible(bool value) {
        visible = value;
        if (!value) {
            pause();
        }
    }
    void AnimationController::tick() {
        if (!worker) {
            return;
        }
        auto result = worker->take();
        if (!result || result->generation != this->generation || result->revision != this->revision) {
            return;
        }
        current_frame = result->frame;
        is_playing = result->playing;
        active_event_rows.clear();
        if (source && result->traversed) {
            const auto &events = source->data.animation.events;
            for (std::size_t n = 0; n < events.size(); ++n) {
                const auto f = events[n].frame_absolute;
                if (f < first_frame() || f > last_play_frame()) {
                    continue;
                }
                const bool crossed = result->loops > 1 ||
                    (result->loops == 1 ? f > result->previous_frame || f <= current_frame
                                        : f > result->previous_frame && f <= current_frame);
                if (crossed) {
                    active_event_rows.push_back(int(n));
                }
            }
        }
        last_frame = current_frame;
        if (result->pose) {
            preview_geometry.publish_pose(std::move(result->pose), result->bounds);
        }
        const auto bounds = ui_text(result->bounds_error), skin = ui_text(result->skin_error);
        const auto next_pose_error = ui_text(result->error);
        const bool notes = bounds != bounds_note || skin != skin_note || next_pose_error != pose_error;
        bounds_note = bounds;
        skin_note = skin;
        pose_error = next_pose_error;
        if (notes) {
            emit changed();
        }
        emit frameChanged();
    }
} // namespace qcodex::desktop
