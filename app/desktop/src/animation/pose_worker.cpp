#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "pose_worker.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <mutex>

namespace qcodex::desktop {
    namespace {
        using Clock = std::chrono::steady_clock;
        struct BoundsKey {
            std::uint64_t generation;
            asset::AssetRef animation;
            const composition::ModelDocument *model;
            std::string animation_key, model_key;
            asset::AnimPlaybackMode mode;
            bool operator==(const BoundsKey &) const = default;
        };
        BoundsKey bounds_key(const PoseRequest &request) {
            return {request.generation,
                request.animation->asset,
                request.model.get(),
                request.animation->data.animation.logical_key,
                request.model->logical_key,
                request.mode};
        }
        localization::Text failure(const diagnostics::Failure &issue) {
            return issue.code + ": " + issue.message;
        }
    } // namespace
    struct PoseWorker::Impl {
        /** @brief 每文档的最新请求、包围盒和交付状态；共享所有权覆盖在途 Jobs 工作。 */
        struct State {
            std::mutex mutex;
            std::optional<PoseRequest> command;
            std::optional<PoseResult> result;
            std::optional<BoundsKey> key, cached;
            std::optional<render::SpatialBounds> bounds;
            localization::Text bounds_error, skin_error;
            std::stop_source bounds_stop;
            Clock::time_point last = Clock::now();
            bool running = false, dirty = false, checked = false;
        };
        std::shared_ptr<State> state = std::make_shared<State>();
        jobs::Executor &executor;
        jobs::TaskHandle task;

        explicit Impl(jobs::Executor &executor) : executor(executor) {}
        ~Impl() {
            state->bounds_stop.request_stop();
            task.cancel();
            task.wait();
        }

        /** @brief 由 GUI 轮询触发单次有限后台求值；不让播放等待占用 Jobs worker。 */
        void dispatch() {
            PoseRequest request;
            std::optional<render::SpatialBounds> bounds;
            localization::Text bounds_error, skin_error;
            bool prepare_bounds = false, checked = false;
            bool traversed = false;
            float previous_frame = 0;
            std::uint64_t loops = 0;
            {
                std::lock_guard lock(state->mutex);
                if (state->running || !state->command || (!state->dirty && !state->command->playing)) {
                    return;
                }
                request = *state->command;
                const auto now = Clock::now();
                const auto dt = state->dirty ? 0.f : std::chrono::duration<float>(now - state->last).count();
                state->last = now;
                const auto &doc = request.animation->data.animation;
                previous_frame = std::clamp(request.frame, request.range_first, request.range_last);
                if (request.playing) {
                    const auto span = request.play_end - request.range_first;
                    if (doc.framerate <= 0 || span <= 0 || request.range_last <= request.range_first) {
                        request.playing = false;
                    } else {
                        request.frame += (std::max)(0.f, dt) * doc.framerate * request.speed;
                        traversed = dt > 0;
                        if (request.frame >= request.play_end) {
                            if (request.looping) {
                                loops = static_cast<std::uint64_t>((request.frame - request.range_first) / span);
                                request.frame =
                                    request.range_first + std::fmod(request.frame - request.range_first, span);
                            } else {
                                request.frame = request.range_last;
                                request.playing = false;
                            }
                        }
                    }
                }
                prepare_bounds = state->cached != state->key;
                bounds = state->bounds;
                bounds_error = state->bounds_error;
                skin_error = state->skin_error;
                checked = state->checked;
                state->running = true;
                state->dirty = false;
            }
            diagnostics::Failure rejected;
            if (!executor.launch(jobs::Lane::cpu,
                    [shared = state,
                        request,
                        bounds,
                        bounds_error,
                        skin_error,
                        prepare_bounds,
                        checked,
                        traversed,
                        previous_frame,
                        loops](std::stop_token stop) mutable -> tasks::Result<void> {
                std::stop_source combined;
                std::stop_callback job_cancel(stop, [&] {
                    combined.request_stop();
                });
                std::stop_callback source_cancel(request.bounds_cancel, [&] {
                    combined.request_stop();
                });
                const auto cancel = combined.get_token();
                const auto key = bounds_key(request);
                PoseResult result;
                result.generation = request.generation;
                result.revision = request.revision;
                result.frame = std::clamp(request.frame, 0.f, float(request.animation->data.animation.last_frame()));
                result.playing = request.playing;
                result.traversed = traversed;
                result.previous_frame = previous_frame;
                result.loops = loops;
                diagnostics::Failure issue;
                if (prepare_bounds) {
                    render::SpatialBounds prepared;
                    if (preview::prepare_animation_bounds(*request.model,
                            *request.animation,
                            *request.binding,
                            request.mode,
                            prepared,
                            issue,
                            cancel)) {
                        bounds = prepared;
                    } else if (issue.kind != diagnostics::FailureKind::cancelled) {
                        bounds_error = failure(issue);
                    }
                }
                diagnostics::Failure skin_issue;
                const auto &doc = request.animation->data.animation;
                if (!cancel.stop_requested()) {
                    if (preview::evaluate_model_pose(*request.model,
                            *request.animation,
                            *request.binding,
                            request.mode,
                            doc.framerate > 0 ? double(result.frame) / doc.framerate : 0,
                            result.pose,
                            issue,
                            cancel,
                            checked ? nullptr : &skin_issue)) {
                        if (!checked) {
                            if (!skin_issue.code.empty()) {
                                skin_error = failure(skin_issue);
                            }
                            checked = true;
                        }
                    } else {
                        result.error = failure(issue);
                        result.playing = request.playing = false;
                    }
                }
                result.bounds = bounds;
                result.bounds_error = bounds_error;
                result.skin_error = skin_error;
                {
                    std::lock_guard lock(shared->mutex);
                    shared->running = false;
                    // 同来源的较新定位请求可复用包围盒，姿态只能交付给原请求代次。
                    if (!cancel.stop_requested() && shared->key == key) {
                        shared->cached = key;
                        shared->bounds = bounds;
                        shared->bounds_error = bounds_error;
                        shared->skin_error = skin_error;
                        shared->checked = checked;
                        if (shared->command && shared->command->generation == request.generation &&
                            shared->command->revision == request.revision) {
                            *shared->command = request;
                            shared->result = std::move(result);
                        }
                    }
                }
                if (cancel.stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                return {};
            },
                    task,
                    rejected)) {
                std::lock_guard lock(state->mutex);
                state->running = false;
                if (state->command && state->command->revision == request.revision &&
                    state->command->generation == request.generation) {
                    PoseResult result;
                    result.generation = request.generation;
                    result.revision = request.revision;
                    result.frame = request.frame;
                    result.error = failure(rejected);
                    state->result = std::move(result);
                    state->command->playing = false;
                }
            }
        }
    };
    PoseWorker::PoseWorker(jobs::Executor &executor) : impl(std::make_unique<Impl>(executor)) {}
    PoseWorker::~PoseWorker() = default;
    void PoseWorker::submit(PoseRequest request) {
        auto &state = *impl->state;
        std::stop_source previous;
        {
            std::lock_guard lock(state.mutex);
            const auto key = bounds_key(request);
            if (state.key != key) {
                previous = state.bounds_stop;
                state.bounds_stop = std::stop_source{};
                state.key = key;
                state.bounds.reset();
                state.bounds_error.clear();
                state.skin_error.clear();
                state.checked = false;
            }
            request.bounds_cancel = state.bounds_stop.get_token();
            state.command = std::move(request);
            state.result.reset();
            state.dirty = true;
        }
        previous.request_stop();
        impl->dispatch();
    }
    void PoseWorker::clear() {
        auto &state = *impl->state;
        std::stop_source previous;
        {
            std::lock_guard lock(state.mutex);
            previous = state.bounds_stop;
            state.key.reset();
            state.cached.reset();
            state.command.reset();
            state.result.reset();
        }
        previous.request_stop();
    }
    std::optional<PoseResult> PoseWorker::take() {
        std::optional<PoseResult> result;
        {
            std::lock_guard lock(impl->state->mutex);
            result = std::move(impl->state->result);
            impl->state->result.reset();
        }
        impl->dispatch();
        return result;
    }
} // namespace qcodex::desktop
