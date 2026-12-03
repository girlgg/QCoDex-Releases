#pragma once
#include <qcodex/jobs/types.hpp>
#include <qcodex/tasks/result.hpp>
#include <condition_variable>
#include <mutex>
#include <stop_token>

namespace qcodex::jobs {
    namespace detail {
        struct Control {
            Control();
            mutable std::mutex mutex;
            mutable std::condition_variable changed;
            Snapshot value;
            std::stop_source stop;
            bool settled = false, resolving = false;
            std::function<void()> cancel_hook, resume_hook;
            std::shared_ptr<std::stop_callback<std::function<void()>>> parent_cancellation;
            std::vector<std::function<void()>> continuations;
            delegates::Event<void()> observers;
            delegates::Event<void()> activity_changed;
            std::chrono::steady_clock::time_point created, transition;
            Snapshot snapshot() const;
            /// @brief 调度器持有队列锁时可只记录事实，返回 true 后须在队列锁外广播 activity_changed。
            bool transition_to(State, WaitReason = WaitReason::none, bool notify = true);
            void request_cancel();
            void request_pause();
            void resume();
            bool boundary(std::function<void()>);
            void wait() const;
            bool wait_for(std::chrono::milliseconds) const;
        };
        /** @brief 实际等待期间让出当前 worker 的逻辑准入，退出等待时恢复。 */
        class WorkerWait final {
        public:
            WorkerWait();
            ~WorkerWait();
            WorkerWait(const WorkerWait &) = delete;
            WorkerWait &operator=(const WorkerWait &) = delete;

        private:
            std::function<void(bool)> control;
        };
        bool assist_worker();
        template<class T>
        using CompletionPolicy = std::function<std::optional<diagnostics::Failure>(const tasks::Result<T> &)>;
        template<class T> struct Shared : Control {
            CompletionPolicy<T> classify;
            std::optional<tasks::Result<T>> result;
            bool consumed = false;
            std::atomic_size_t producers{0};
        };
    }
}
