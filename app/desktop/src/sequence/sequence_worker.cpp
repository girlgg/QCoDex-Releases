#include <qcodex/preview/rendering.hpp>
#include <qcodex/localization/message.hpp>
// Only the latest command and result are published.
#include "sequence_worker.hpp"
#include <qcodex/animation/skinning.hpp>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace qcodex::desktop {
    struct SequenceWorker::Impl {
        std::mutex mutex;
        std::condition_variable wake;
        bool shutdown = false, clearing = false;
        std::optional<SequencePoseRequest> command;
        std::optional<SequencePoseResult> result;
        std::thread thread;
        Impl()
            : thread([this] {
                  run();
              }) {}
        ~Impl() {
            {
                std::lock_guard lock(mutex);
                shutdown = true;
                command.reset();
            }
            wake.notify_one();
            thread.join();
        }
        void run() {
            using Clock = std::chrono::steady_clock;
            std::optional<SequencePoseRequest> active;
            std::unique_ptr<sequence::EvaluationWorkspace> workspace;
            std::shared_ptr<const sequence::Playback> workspace_playback;
            auto last = Clock::now();
            bool dirty = false;
            for (;;) {
                {
                    std::lock_guard lock(mutex);
                    if (shutdown) {
                        return;
                    }
                    if (clearing) {
                        active.reset();
                        workspace.reset();
                        workspace_playback.reset();
                        clearing = false;
                    }
                    if (command) {
                        active = std::move(command);
                        command.reset();
                        last = Clock::now();
                        dirty = true;
                    }
                }
                if (active && (dirty || active->playing)) {
                    auto &request = *active;
                    if (workspace_playback != request.playback) {
                        workspace_playback = request.playback;
                        workspace = std::make_unique<sequence::EvaluationWorkspace>(workspace_playback);
                    }
                    const auto read_clock = [&]() -> preview::SequencePosePosition {
                        const auto now = Clock::now();
                        const auto elapsed = std::chrono::duration<float>(now - last).count();
                        last = now;
                        if (request.playing && request.audio_cursor) {
                            request.time = std::min(request.playback->duration,
                                float(double(request.audio_cursor->frame.load(std::memory_order_acquire)) /
                                    request.audio_rate));
                            if (request.audio_cursor->ended.load(std::memory_order_acquire)) {
                                request.time = request.playback->duration;
                                request.playing = false;
                            } else if (request.looping && request.time >= request.playback->duration) {
                                request.time = 0;
                            }
                        } else if (request.playing) {
                            request.time += (std::max)(elapsed, 0.f);
                            if (request.time >= request.playback->duration && request.looping) {
                                request.time = std::fmod(request.time, request.playback->duration);
                            } else if (request.time >= request.playback->duration) {
                                request.time = request.playback->duration;
                                request.playing = false;
                            }
                        }
                        return {request.time, request.playing};
                    };
                    SequencePoseResult next;
                    next.revision = request.revision;
                    std::shared_ptr<const preview::GeometryPose> prepared_value;
                    diagnostics::Failure prepared_failure;
                    workspace->inspect_bone(request.inspected_bone);
                    const bool prepared =
                        preview::evaluate_sequence_pose(*workspace, read_clock, prepared_value, prepared_failure);
                    next.time = request.time;
                    next.playing = request.playing;
                    if (prepared) {
                        next.pose = std::move(prepared_value);
                        next.bone_trace = workspace->bone_trace();
                        if (request.camera_bone && *request.camera_bone < workspace->worlds().size()) {
                            next.camera = workspace->worlds()[*request.camera_bone];
                        }
                    } else {
                        next.error = prepared_failure.code + ": " + prepared_failure.message;
                        request.playing = next.playing = false;
                    }
                    {
                        std::lock_guard lock(mutex);
                        if (!command && !clearing && !shutdown) {
                            result = std::move(next);
                        }
                    }
                    dirty = false;
                }
                std::unique_lock lock(mutex);
                const auto pending = [&] {
                    return shutdown || clearing || command.has_value();
                };
                if (active && active->playing) {
                    wake.wait_until(lock, last + std::chrono::microseconds(8333), pending);
                } else {
                    wake.wait(lock, pending);
                }
            }
        }
    };
    SequenceWorker::SequenceWorker() : impl(std::make_unique<Impl>()) {}
    SequenceWorker::~SequenceWorker() = default;
    void SequenceWorker::submit(SequencePoseRequest value) {
        {
            std::lock_guard lock(impl->mutex);
            impl->command = std::move(value);
        }
        impl->wake.notify_one();
    }
    void SequenceWorker::clear() {
        {
            std::lock_guard lock(impl->mutex);
            impl->clearing = true;
            impl->command.reset();
            impl->result.reset();
        }
        impl->wake.notify_one();
    }
    std::optional<SequencePoseResult> SequenceWorker::take() {
        std::lock_guard lock(impl->mutex);
        auto result = std::move(impl->result);
        impl->result.reset();
        return result;
    }
} // namespace qcodex::desktop
