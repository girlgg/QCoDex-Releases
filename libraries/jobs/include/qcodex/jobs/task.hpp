#pragma once
#include <qcodex/jobs/types.hpp>
#include <qcodex/jobs/detail/task_state.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <coroutine>
#include <type_traits>

namespace qcodex::jobs {
    /**
     * @brief 实际异步操作的取消与进度发布能力；不作为普通同步业务步骤的驱动器。
     */
    class TaskContext {
    public:
        TaskContext() = default;
        explicit TaskContext(std::shared_ptr<detail::Control> state) : state(std::move(state)) {}
        TaskId id() const {
            return state ? state->value.id : 0;
        }
        std::stop_token stop_token() const {
            return state ? state->stop.get_token() : std::stop_token{};
        }
        void report(Progress) const;
        void parent(TaskId) const;
        void priority(Priority) const;
        void running() const;
        void waiting(WaitReason) const;
        void step(Step) const;
        /**
         * @brief 在普通工作的明确安全点暂停新步骤；取消时返回 false。
         * @note 等待期间可帮助当前执行池推进其它工作，不强行中断正在执行的业务函数。
         */
        bool checkpoint() const;
        /// @brief 当前线程实际执行关联；没有后台关联时返回空上下文。
        static TaskContext current();
        Snapshot snapshot() const {
            return state ? state->snapshot() : Snapshot{};
        }

    protected:
        std::shared_ptr<detail::Control> state;

    private:
        void inherit_current() const;
        friend class Executor;
    };
    /**
     * @brief 共享任务控制与状态观察视图，不消费 T 结果。
     */
    class TaskView : public TaskContext {
    public:
        TaskView() = default;
        explicit TaskView(std::shared_ptr<detail::Control> shared) : TaskContext(std::move(shared)) {}
        std::weak_ptr<detail::Control> weak_control() const {
            return state;
        }
        bool valid() const {
            return bool(state);
        }
        bool ready() const {
            if (!state) {
                return true;
            }
            std::lock_guard lock(state->mutex);
            return state->settled;
        }
        Outcome outcome() const {
            const auto value = snapshot();
            return {value.state, value.failure};
        }
        void wait() const {
            if (state) {
                state->wait();
            }
        }
        bool wait_for(std::chrono::milliseconds time) const {
            return !state || state->wait_for(time);
        }
        tasks::Result<void> get() const {
            wait();
            const auto value = snapshot();
            if (value.failure) {
                return *value.failure;
            }
            return {};
        }
        void cancel() const {
            if (state) {
                state->request_cancel();
            }
        }
        void pause() const {
            if (state) {
                state->request_pause();
            }
        }
        void resume() const {
            if (state) {
                state->resume();
            }
        }
        /** @brief 订阅排队、执行、暂停、取消请求及结算事实；锁外同步调用，不包含业务进度。先订阅再读取初始 snapshot。 */
        delegates::SubscriptionView<void()> OnActivityChanged() const {
            return state ? state->activity_changed.Subscriptions() : delegates::SubscriptionView<void()>{};
        }
        /// @brief 只观察结算；已结算时同样经 dispatch 交付，不消费结果。
        Subscription observe(Dispatch dispatch, std::function<void(Snapshot)> callback) const {
            auto live = std::make_shared<std::atomic_bool>(true);
            auto self = *this;
            auto notify = [self, live, dispatch = std::move(dispatch), callback = std::move(callback)] {
                dispatch([self, live, callback] {
                    if (live->load()) {
                        callback(self.snapshot());
                    }
                }, [](diagnostics::Failure) {
                });
            };
            delegates::Connection connection;
            bool ready = false;
            if (state) {
                std::lock_guard lock(state->mutex);
                ready = state->settled;
                if (!ready) {
                    connection = state->observers.Subscriptions().Subscribe(notify);
                }
            } else {
                ready = true;
            }
            if (ready) {
                notify();
            }
            return Subscription(live, std::move(connection));
        }
    };
    /** @brief 真实后台执行边界的任务关联；仅影响当前线程，析构恢复先前关联。 */
    class ExecutionScope final {
    public:
        explicit ExecutionScope(TaskContext context);
        ~ExecutionScope();
        ExecutionScope(const ExecutionScope &) = delete;
        ExecutionScope &operator=(const ExecutionScope &) = delete;

    private:
        struct Impl;
        std::unique_ptr<Impl> scope;
    };
    template<class T> class Task;
    template<class T> using Future = Task<T>;
    /**
     * @brief 异步结算的共享发布端，保存结果并唤醒依赖；不是同步步骤的结果包装。
     */
    template<class T> class Promise {
    public:
        explicit Promise(detail::CompletionPolicy<T> classify = {}) : shared(std::make_shared<detail::Shared<T>>()) {
            ++shared->producers;
            shared->classify = std::move(classify);
        }
        Promise(const Promise &other) : shared(other.shared) {
            if (shared) {
                ++shared->producers;
            }
        }
        Promise(Promise &&other) noexcept : shared(std::move(other.shared)) {}
        Promise &operator=(const Promise &other) {
            if (this != &other) {
                release();
                shared = other.shared;
                if (shared) {
                    ++shared->producers;
                }
            }
            return *this;
        }
        Promise &operator=(Promise &&other) noexcept {
            if (this != &other) {
                release();
                shared = std::move(other.shared);
            }
            return *this;
        }
        ~Promise() {
            release();
        }
        Task<T> task() const;
        Future<T> future() const {
            return task();
        }
        TaskContext context() const {
            return TaskContext(shared);
        }
        void forward(const Task<T> &) const;
        /// @note 在同一锁内先发布结果和终态，再投递观察 / continuation；迟到取消不重写已结算状态。
        bool resolve(tasks::Result<T> result, bool waiting_only = false) const {
            std::optional<diagnostics::Failure> failure = !result ? std::optional(result.error()) : std::nullopt;
            bool reserved = false;
            if (result && shared->classify) {
                {
                    std::lock_guard lock(shared->mutex);
                    if (shared->settled || shared->resolving ||
                        (waiting_only && shared->value.state == State::running)) {
                        return false;
                    }
                    shared->resolving = true;
                    reserved = true;
                }
                // 分类函数可以观察任务；不得持有内部状态锁调用领域代码。
                failure = shared->classify(result);
            }
            std::function<void()> cancel_hook, resume_hook;
            std::vector<std::function<void()>> callbacks;
            {
                std::lock_guard lock(shared->mutex);
                if (!reserved &&
                    (shared->settled || shared->resolving || (waiting_only && shared->value.state == State::running))) {
                    return false;
                }
                const auto now = std::chrono::steady_clock::now();
                const auto last = std::chrono::duration<double, std::milli>(now - shared->transition).count();
                if (shared->value.paused) {
                    shared->value.paused_ms += last;
                } else if (shared->value.state == State::running) {
                    shared->value.active_ms += last;
                } else if (shared->value.waiting == WaitReason::dependency) {
                    shared->value.dependency_ms += last;
                } else if (shared->value.waiting == WaitReason::quota) {
                    shared->value.quota_ms += last;
                } else {
                    shared->value.queued_ms += last;
                }
                shared->value.elapsed_ms = std::chrono::duration<double, std::milli>(now - shared->created).count();
                shared->value.state = !failure                             ? State::succeeded
                    : failure->kind == diagnostics::FailureKind::cancelled ? State::cancelled
                                                                           : State::failed;
                shared->value.failure = failure;
                /// @note 领域报告可以保留已提交成果及失败终态，结算载荷只留在实际异步发布边界。
                if (failure && result) {
                    if constexpr (!std::is_void_v<T>) {
                        result = tasks::Result<T>::partial(std::move(result).value(), *failure);
                    } else {
                        result = *failure;
                    }
                }
                shared->result.emplace(std::move(result));
                shared->settled = true;
                shared->value.paused = false;
                shared->value.pause_requested = false;
                shared->value.waiting = WaitReason::none;
                callbacks.swap(shared->continuations);
                cancel_hook = std::move(shared->cancel_hook);
                resume_hook = std::move(shared->resume_hook);
            }
            shared->changed.notify_all();
            shared->activity_changed.Broadcast();
            shared->activity_changed.DisconnectAll();
            shared->observers.Broadcast();
            shared->observers.DisconnectAll();
            for (auto &callback : callbacks) {
                callback();
            }
            return true;
        }
        void on_cancel(std::function<void()> callback) const {
            std::function<void()> previous;
            bool call = false;
            {
                std::lock_guard lock(shared->mutex);
                if (shared->settled) {
                    return;
                }
                previous = std::move(shared->cancel_hook);
                shared->cancel_hook = callback;
                call = shared->stop.stop_requested();
            }
            if (call) {
                callback();
            }
        }
        void running() const {
            shared->transition_to(State::running);
        }
        void waiting(WaitReason reason) const {
            shared->transition_to(State::queued, reason);
        }
        void allow_pause(bool enabled = true) const {
            {
                std::lock_guard lock(shared->mutex);
                if (shared->settled) {
                    return;
                }
                shared->value.pausable = enabled;
            }
            shared->activity_changed.Broadcast();
        }
        bool boundary(std::function<void()> resume) const {
            return shared->boundary(std::move(resume));
        }

    private:
        void release() {
            if (shared && shared->producers.fetch_sub(1) == 1) {
                resolve(
                    diagnostics::Failure{"broken_promise", "Asynchronous producer ended without publishing a result"});
            }
        }
        std::shared_ptr<detail::Shared<T>> shared;
    };
    namespace detail {
        template<class R> struct Value {
            using type = std::remove_cvref_t<R>;
            static constexpr bool task = false;
        };
        template<class U> struct Value<tasks::Result<U>> {
            using type = U;
            static constexpr bool task = false;
        };
        template<class U> struct Value<Task<U>> {
            using type = U;
            static constexpr bool task = true;
        };
    }
    /**
     * @brief 实际异步工作的共享句柄；丢弃句柄不会取消工作或阻塞等待。
     * @note 复制仅共享控制状态，不复制结果。非 void 结果只能由 get、then、finally、all 或 consume 之一消费一次；面板使用 TaskView。
     */
    template<class T> class Task {
    public:
        using value_type = T;
        Task() = default;
        bool valid() const {
            return bool(shared);
        }
        TaskView view() const {
            return TaskView(shared);
        }
        operator TaskView() const {
            return view();
        }
        TaskId id() const {
            return shared ? shared->value.id : 0;
        }
        bool ready() const {
            if (!shared) {
                return true;
            }
            std::lock_guard lock(shared->mutex);
            return shared->settled;
        }
        void cancel() const {
            if (shared) {
                shared->request_cancel();
            }
        }
        void pause() const {
            if (shared) {
                shared->request_pause();
            }
        }
        void resume() const {
            if (shared) {
                shared->resume();
            }
        }
        Snapshot snapshot() const {
            return shared ? shared->snapshot() : Snapshot{};
        }
        Outcome outcome() const {
            const auto s = snapshot();
            return {s.state, s.failure};
        }
        TaskContext context() const {
            return TaskContext(shared);
        }
        void wait() const {
            if (shared) {
                shared->wait();
            }
        }
        bool wait_for(std::chrono::milliseconds time) const {
            return !shared || shared->wait_for(time);
        }
        tasks::Result<T> get() const {
            wait();
            if (!shared) {
                if constexpr (std::is_void_v<T>) {
                    return {};
                } else {
                    std::terminate();
                }
            }
            std::lock_guard lock(shared->mutex);
            if constexpr (std::is_void_v<T>) {
                return *shared->result;
            } else {
                if (shared->consumed) {
                    std::terminate();
                }
                shared->consumed = true;
                return std::move(*shared->result);
            }
        }
        /// @note 只有一个结果消费者；观察状态不会消费 T。回调在 dispatch 执行线程运行，拒绝时在拒绝线程接收 Failure。
        void consume(Dispatch dispatch, std::function<void(tasks::Result<T>)> callback) const {
            auto self = *this;
            when_ready([self, dispatch = std::move(dispatch), callback = std::move(callback)]() mutable {
                auto call = std::make_shared<std::function<void(tasks::Result<T>)>>(std::move(callback));
                dispatch([self, call] {
                    (*call)(self.get());
                }, [self, call](diagnostics::Failure error) {
                    (*call)(std::move(error));
                });
            });
        }
        Subscription observe(Dispatch dispatch, std::function<void(Snapshot)> callback) const {
            return view().observe(std::move(dispatch), std::move(callback));
        }
        template<class F> auto finally(Dispatch dispatch, F function) const {
            static_assert(std::is_void_v<std::invoke_result_t<F, const tasks::Result<T> &>>,
                "Cleanup observes the result; use then to transform successful values");
            Promise<T> promise([self = *this](const tasks::Result<T> &) {
                return self.outcome().failure;
            });
            auto next = promise.task();
            const auto source = snapshot();
            promise.context().parent(source.parent);
            promise.context().priority(source.priority);
            promise.waiting(WaitReason::dependency);
            consume(std::move(dispatch), [promise, function = std::move(function)](tasks::Result<T> result) mutable {
                promise.running();
                ExecutionScope scope(promise.context());
                function(result);
                promise.resolve(std::move(result));
            });
            return next;
        }
        template<class F>
            requires(!std::is_void_v<T>)
        auto then(Dispatch dispatch, F function) const {
            using R = std::invoke_result_t<F, T>;
            using U = typename detail::Value<R>::type;
            Promise<U> promise;
            auto next = promise.task();
            const auto source = snapshot();
            promise.context().parent(source.parent);
            promise.context().priority(source.priority);
            promise.waiting(WaitReason::dependency);
            promise.on_cancel([promise] {
                promise.resolve(diagnostics::cancellation_failure(), true);
            });
            consume(std::move(dispatch),
                [self = *this, promise, function = std::move(function)](tasks::Result<T> result) mutable {
                if (promise.task().ready()) {
                    return;
                }
                if (const auto failure = self.outcome().failure) {
                    promise.resolve(*failure);
                    return;
                }
                if (!result) {
                    promise.resolve(result.error());
                    return;
                }
                promise.running();
                if (promise.task().ready()) {
                    return;
                }
                ExecutionScope scope(promise.context());
                if constexpr (detail::Value<R>::task) {
                    auto inner = function(std::move(result).value());
                    promise.waiting(WaitReason::dependency);
                    promise.on_cancel([inner] {
                        inner.cancel();
                    });
                    inner.when_ready([inner, promise] {
                        promise.forward(inner);
                    });
                } else {
                    promise.resolve(function(std::move(result).value()));
                }
            });
            return next;
        }
        template<class F>
            requires std::is_void_v<T>
        auto then(Dispatch dispatch, F function) const {
            using R = std::invoke_result_t<F>;
            using U = typename detail::Value<R>::type;
            Promise<U> promise;
            auto next = promise.task();
            const auto source = snapshot();
            promise.context().parent(source.parent);
            promise.context().priority(source.priority);
            promise.waiting(WaitReason::dependency);
            promise.on_cancel([promise] {
                promise.resolve(diagnostics::cancellation_failure(), true);
            });
            consume(std::move(dispatch),
                [self = *this, promise, function = std::move(function)](tasks::Result<T> result) mutable {
                if (promise.task().ready()) {
                    return;
                }
                if (const auto failure = self.outcome().failure) {
                    promise.resolve(*failure);
                    return;
                }
                if (!result) {
                    promise.resolve(result.error());
                    return;
                }
                promise.running();
                if (promise.task().ready()) {
                    return;
                }
                ExecutionScope scope(promise.context());
                if constexpr (detail::Value<R>::task) {
                    auto inner = function();
                    promise.waiting(WaitReason::dependency);
                    promise.on_cancel([inner] {
                        inner.cancel();
                    });
                    inner.when_ready([inner, promise] {
                        promise.forward(inner);
                    });
                } else {
                    promise.resolve(function());
                }
            });
            return next;
        }
        /** @brief 在结算线程、状态锁外通知；已经结算时在调用线程立即通知，回调不得阻塞。 */
        void when_ready(std::function<void()> callback) const {
            if (!shared) {
                callback();
                return;
            }
            bool call = false;
            {
                std::lock_guard lock(shared->mutex);
                if (shared->settled) {
                    call = true;
                } else {
                    shared->continuations.push_back(callback);
                }
            }
            if (call) {
                callback();
            }
        }

    private:
        explicit Task(std::shared_ptr<detail::Shared<T>> value) : shared(std::move(value)) {}
        std::shared_ptr<detail::Shared<T>> shared;
        friend class Promise<T>;
    };
    template<class T> Task<T> Promise<T>::task() const {
        return Task<T>(shared);
    }
    template<class T> void Promise<T>::forward(const Task<T> &task) const {
        const auto failure = task.outcome().failure;
        {
            std::lock_guard lock(shared->mutex);
            if (shared->settled) {
                return;
            }
            shared->classify = [failure](const tasks::Result<T> &) {
                return failure;
            };
        }
        resolve(task.get());
    }
    template<class T> Task<std::vector<T>> all(std::vector<Task<T>> dependencies) {
        struct Join {
            std::mutex mutex;
            std::vector<std::optional<T>> values;
            std::optional<diagnostics::Failure> failure;
            std::size_t left;
            Promise<std::vector<T>> promise;
        };
        auto join = std::make_shared<Join>();
        join->values.resize(dependencies.size());
        join->left = dependencies.size();
        auto result = join->promise.task();
        join->promise.on_cancel([dependencies] {
            for (const auto &task : dependencies) {
                task.cancel();
            }
        });
        join->promise.waiting(WaitReason::dependency);
        if (dependencies.empty()) {
            join->promise.resolve(std::vector<T>{});
            return result;
        }
        for (std::size_t i = 0; i < dependencies.size(); ++i) {
            auto task = dependencies[i];
            task.when_ready([join, task, i] {
                auto value = task.get();
                const auto terminal = task.outcome();
                std::vector<T> values;
                std::optional<diagnostics::Failure> failure;
                {
                    std::lock_guard lock(join->mutex);
                    const auto issue = terminal.failure ? terminal.failure
                        : !value                        ? std::optional(value.error())
                                                        : std::nullopt;
                    if (issue &&
                        (!join->failure ||
                            (join->failure->kind == diagnostics::FailureKind::cancelled &&
                                issue->kind != diagnostics::FailureKind::cancelled))) {
                        join->failure = *issue;
                    }
                    if (value) {
                        join->values[i].emplace(std::move(value).value());
                    }
                    if (--join->left) {
                        return;
                    }
                    failure = join->failure;
                    if (!failure) {
                        for (auto &item : join->values) {
                            values.push_back(std::move(*item));
                        }
                    }
                }
                if (failure) {
                    join->promise.resolve(*failure);
                } else {
                    join->promise.resolve(std::move(values));
                }
            });
        }
        return result;
    }
    /// @note 可恢复工作由 runner 持有、驱动和销毁帧；嵌套工作共用 cursor 和安全暂停边界。
    namespace detail {
        struct WorkCursor {
            std::coroutine_handle<> active;
            TaskView dependency;
            std::function<void(std::function<void()>)> when_ready;
        };
        struct WorkPromise {
            WorkCursor *cursor = nullptr;
            std::coroutine_handle<> parent;
            std::suspend_always initial_suspend() noexcept {
                return {};
            }
            struct Final {
                bool await_ready() noexcept {
                    return false;
                }
                template<class P> std::coroutine_handle<> await_suspend(std::coroutine_handle<P> h) noexcept {
                    auto &p = h.promise();
                    if (p.parent) {
                        p.cursor->active = p.parent;
                        return p.parent;
                    }
                    return std::noop_coroutine();
                }
                void await_resume() noexcept {}
            };
            Final final_suspend() noexcept {
                return {};
            }
            std::suspend_always yield_value(std::monostate) noexcept {
                return {};
            }
            void unhandled_exception() {
                std::terminate();
            }
        };
    } // namespace detail
    /// @note 等待未就绪 Task 只挂起协程帧；launch 驱动在 resume 返回后登记 continuation，不阻塞 worker，也不在依赖完成线程内联恢复该帧。
    template<class T> struct TaskAwaiter {
        Task<T> task;
        bool await_ready() const {
            return task.ready();
        }
        template<class P> void await_suspend(std::coroutine_handle<P> frame) {
            auto &cursor = *frame.promise().cursor;
            cursor.dependency = task.view();
            cursor.when_ready = [task = task](std::function<void()> resume) {
                task.when_ready(std::move(resume));
            };
        }
        tasks::Result<T> await_resume() {
            return task.get();
        }
    };
    template<class T> TaskAwaiter<T> operator co_await(Task<T> task) {
        return {std::move(task)};
    }
    class TaskScope;
    template<class T> class Work {
    public:
        using value_type = T;
        struct promise_type : detail::WorkPromise {
            std::optional<tasks::Result<T>> result;
            Work get_return_object() {
                return Work(Handle::from_promise(*this));
            }
            void return_value(tasks::Result<T> value) {
                result.emplace(std::move(value));
            }
        };
        using Handle = std::coroutine_handle<promise_type>;
        Work(Work &&other) noexcept : handle(std::exchange(other.handle, {})) {}
        Work &operator=(Work &&other) noexcept {
            if (this != &other) {
                if (handle) {
                    handle.destroy();
                }
                handle = std::exchange(other.handle, {});
            }
            return *this;
        }
        ~Work() {
            if (handle) {
                handle.destroy();
            }
        }
        struct Awaiter {
            Handle child;
            ~Awaiter() {
                if (child) {
                    child.destroy();
                }
            }
            bool await_ready() noexcept {
                return false;
            }
            template<class P> std::coroutine_handle<> await_suspend(std::coroutine_handle<P> parent) noexcept {
                child.promise().parent = parent;
                child.promise().cursor = parent.promise().cursor;
                child.promise().cursor->active = child;
                return child;
            }
            tasks::Result<T> await_resume() {
                return std::move(*child.promise().result);
            }
        };
        Awaiter operator co_await() && {
            return {std::exchange(handle, {})};
        }

    private:
        explicit Work(Handle h) : handle(h) {}
        bool resume(detail::WorkCursor &cursor) {
            if (!handle.promise().cursor) {
                handle.promise().cursor = &cursor;
                cursor.active = handle;
            }
            cursor.active.resume();
            return handle.done();
        }
        tasks::Result<T> result() {
            return std::move(*handle.promise().result);
        }
        Handle handle;
        friend class TaskScope;
        friend class Executor;
    };
    namespace detail {
        template<class T> struct Value<Work<T>> {
            using type = T;
            static constexpr bool task = false;
        };
    } // namespace detail
    using TaskHandle = TaskView;
}
