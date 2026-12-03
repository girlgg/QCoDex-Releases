#include <qcodex/jobs/task.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
namespace qcodex::jobs {
    namespace {
        std::atomic<TaskId> next_id{1};
        thread_local TaskContext context;
        using Clock = std::chrono::steady_clock;
        double milliseconds(Clock::duration value) {
            return std::chrono::duration<double, std::milli>(value).count();
        }
    }
    namespace detail {
        Control::Control() : created(Clock::now()), transition(created) {
            value.id = next_id.fetch_add(1);
        }
        Snapshot Control::snapshot() const {
            std::lock_guard lock(mutex);
            auto result = value;
            const auto now = Clock::now();
            if (!settled) {
                result.elapsed_ms = milliseconds(now - created);
                if (value.paused) {
                    result.paused_ms += milliseconds(now - transition);
                } else if (value.state == State::running) {
                    result.active_ms += milliseconds(now - transition);
                } else if (value.waiting == WaitReason::dependency) {
                    result.dependency_ms += milliseconds(now - transition);
                } else if (value.waiting == WaitReason::quota) {
                    result.quota_ms += milliseconds(now - transition);
                } else {
                    result.queued_ms += milliseconds(now - transition);
                }
            }
            return result;
        }
        bool Control::transition_to(State next, WaitReason reason, bool notify) {
            std::unique_lock lock(mutex);
            if (settled || (value.state == next && value.waiting == reason)) {
                return false;
            }
            const auto now = Clock::now();
            const auto ms = milliseconds(now - transition);
            if (value.paused) {
                value.paused_ms += ms;
            } else if (value.state == State::running) {
                value.active_ms += ms;
            } else if (value.waiting == WaitReason::dependency) {
                value.dependency_ms += ms;
            } else if (value.waiting == WaitReason::quota) {
                value.quota_ms += ms;
            } else {
                value.queued_ms += ms;
            }
            value.state = next;
            value.waiting = reason;
            transition = now;
            lock.unlock();
            if (notify) {
                activity_changed.Broadcast();
            }
            return true;
        }
        void Control::request_cancel() {
            std::function<void()> hook;
            {
                std::lock_guard lock(mutex);
                if (settled || value.cancel_requested) {
                    return;
                }
                value.cancel_requested = true;
                hook = cancel_hook;
            }
            activity_changed.Broadcast();
            stop.request_stop();
            changed.notify_all();
            if (hook) {
                hook();
            }
        }
        void Control::request_pause() {
            std::unique_lock lock(mutex);
            if (!settled && value.pausable && !value.cancel_requested) {
                value.pause_requested = true;
                lock.unlock();
                activity_changed.Broadcast();
            }
        }
        void Control::resume() {
            std::function<void()> callback;
            {
                std::lock_guard lock(mutex);
                if (settled) {
                    return;
                }
                value.pause_requested = false;
                if (value.paused) {
                    value.paused_ms += milliseconds(Clock::now() - transition);
                    transition = Clock::now();
                    value.paused = false;
                    value.waiting = WaitReason::queue;
                    callback = std::move(resume_hook);
                }
            }
            activity_changed.Broadcast();
            changed.notify_all();
            if (callback) {
                callback();
            }
        }
        bool Control::boundary(std::function<void()> resume) {
            std::unique_lock lock(mutex);
            if (settled || !value.pause_requested || stop.stop_requested()) {
                return false;
            }
            const auto now = Clock::now();
            if (value.state == State::running) {
                value.active_ms += milliseconds(now - transition);
            } else if (value.waiting == WaitReason::dependency) {
                value.dependency_ms += milliseconds(now - transition);
            } else if (value.waiting == WaitReason::quota) {
                value.quota_ms += milliseconds(now - transition);
            } else {
                value.queued_ms += milliseconds(now - transition);
            }
            transition = now;
            value.paused = true;
            value.state = State::queued;
            value.waiting = WaitReason::paused;
            resume_hook = std::move(resume);
            lock.unlock();
            activity_changed.Broadcast();
            return true;
        }
        void Control::wait() const {
            const WorkerWait waiting;
            std::unique_lock lock(mutex);
            while (!settled) {
                lock.unlock();
                const bool helped = assist_worker();
                lock.lock();
                if (!helped) {
                    changed.wait_for(lock, std::chrono::milliseconds(2), [&] {
                        return settled;
                    });
                }
            }
        }
        bool Control::wait_for(std::chrono::milliseconds time) const {
            const auto deadline = Clock::now() + time;
            const WorkerWait waiting;
            std::unique_lock lock(mutex);
            while (!settled && Clock::now() < deadline) {
                lock.unlock();
                const bool helped = assist_worker();
                lock.lock();
                if (!helped) {
                    changed.wait_until(lock, std::min(deadline, Clock::now() + std::chrono::milliseconds(2)), [&] {
                        return settled;
                    });
                }
            }
            return settled;
        }
    }
    struct ExecutionScope::Impl {
        TaskContext previous;
        measurement::Association association;
        explicit Impl(TaskContext next)
            : previous(context), association([&] {
                  auto value = measurement::correlation();
                  const auto snapshot = next.snapshot();
                  if (next.id()) {
                      value.task = std::to_string(snapshot.id);
                  }
                  return value;
              }) {
            context = std::move(next);
        }
        ~Impl() {
            context = previous;
        }
    };
    TaskContext TaskContext::current() {
        return context;
    }
    void TaskContext::inherit_current() const {
        if (!state || !context.state || state == context.state) {
            return;
        }
        const auto owner = context;
        const std::weak_ptr<detail::Control> weak = state;
        auto cancellation = std::make_shared<std::stop_callback<std::function<void()>>>(owner.stop_token(), [weak] {
            if (auto child = weak.lock()) {
                child->request_cancel();
            }
        });
        std::lock_guard lock(state->mutex);
        if (!state->value.parent) {
            state->value.parent = owner.id();
            state->parent_cancellation = std::move(cancellation);
        }
    }
    bool TaskContext::checkpoint() const {
        if (!state) {
            return true;
        }
        if (state->stop.stop_requested()) {
            return false;
        }
        const auto paused = state->boundary([shared = state] {
            shared->changed.notify_all();
        });
        if (!paused) {
            return !state->stop.stop_requested();
        }
        const detail::WorkerWait waiting;
        std::unique_lock lock(state->mutex);
        while (state->value.paused && !state->stop.stop_requested() && !state->settled) {
            lock.unlock();
            const bool helped = detail::assist_worker();
            lock.lock();
            if (!helped) {
                state->changed.wait_for(lock, std::chrono::milliseconds(2), [&] {
                    return !state->value.paused || state->stop.stop_requested() || state->settled;
                });
            }
        }
        const bool proceed = !state->stop.stop_requested() && !state->settled;
        lock.unlock();
        if (proceed) {
            running();
        }
        return proceed;
    }
    void TaskContext::priority(Priority priority) const {
        if (!state) {
            return;
        }
        std::lock_guard lock(state->mutex);
        if (!state->settled) {
            state->value.priority = priority;
        }
    }
    void TaskContext::parent(TaskId owner) const {
        if (!state) {
            return;
        }
        std::lock_guard lock(state->mutex);
        if (!state->settled) {
            state->value.parent = owner;
        }
    }
    void TaskContext::running() const {
        if (state) {
            state->transition_to(State::running);
        }
    }
    void TaskContext::waiting(WaitReason reason) const {
        if (state) {
            state->transition_to(State::queued, reason);
        }
    }
    void TaskContext::report(Progress progress) const {
        if (!state) {
            return;
        }
        std::lock_guard lock(state->mutex);
        if (!state->settled) {
            state->value.progress = std::move(progress);
        }
    }
    void TaskContext::step(Step step) const {
        if (!state) {
            return;
        }
        std::lock_guard lock(state->mutex);
        if (state->settled) {
            return;
        }
        auto &steps = state->value.steps;
        const auto at = std::ranges::find(steps, step.id, &Step::id);
        if (at != steps.end()) {
            *at = std::move(step);
        } else if (steps.size() < 100) {
            steps.push_back(std::move(step));
        }
    }
    ExecutionScope::ExecutionScope(TaskContext context) : scope(std::make_unique<Impl>(std::move(context))) {}
    ExecutionScope::~ExecutionScope() = default;
}
