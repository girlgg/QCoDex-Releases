#include <qcodex/jobs/executor.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <algorithm>
#include <deque>
#include <thread>

namespace qcodex::jobs {
    namespace {
        using ActivityChanges = std::vector<std::shared_ptr<detail::Control>>;
        void publish_activity(const ActivityChanges &changes) {
            for (const auto &state : changes) {
                state->activity_changed.Broadcast();
            }
        }
        using Clock = std::chrono::steady_clock;
        thread_local bool worker_thread = false;
        thread_local std::function<bool(TaskId)> worker_assist;
        thread_local void *worker_executor = nullptr;
        thread_local std::function<void(bool)> worker_slot;
        std::uint64_t elapsed(Clock::time_point start) {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        }
    }
    namespace detail {
        bool assist_worker() {
            // 复制回调，嵌套执行会替换当前线程关联，不能调用正在被替换的 function 本体。
            auto assist = worker_assist;
            return assist && assist(0);
        }
        WorkerWait::WorkerWait() : control(worker_slot) {
            if (control) {
                control(true);
            }
        }
        WorkerWait::~WorkerWait() {
            if (control) {
                control(false);
            }
        }
    }
    struct Executor::Impl : std::enable_shared_from_this<Impl> {
        struct Job {
            Promise<void> promise;
            Work work;
            Completion completion;
            TaskContext progress;
            Priority priority = Priority::foreground;
            Lane lane;
            std::size_t suspension = 0;
            Clock::time_point enqueued = Clock::now();
            measurement::Correlation correlation = measurement::correlation();
        };
        mutable std::mutex mutex;
        std::mutex shutdown_mutex;
        std::condition_variable changed;
        std::array<std::deque<std::shared_ptr<Job>>, 4> pending;
        std::vector<std::shared_ptr<Job>> active;
        std::array<LaneStatistics, 4> statistics;
        Configuration configuration;
        bool accepting = true, stopping = false;
        std::vector<std::weak_ptr<detail::Control>> roots;
        std::array<std::vector<std::jthread>, 2> workers;
        std::size_t turn = 0;
        std::array<unsigned, 4> foreground_runs{};
        explicit Impl(Configuration config) : configuration(config) {}
        void finish(
            const std::shared_ptr<Job> &job, tasks::Result<void> result, std::uint64_t wait, std::uint64_t execute) {
            ActivityChanges changes;
            const auto outcome = Outcome{result                                  ? State::succeeded
                    : result.error().kind == diagnostics::FailureKind::cancelled ? State::cancelled
                                                                                 : State::failed,
                result ? std::optional<diagnostics::Failure>{} : result.error()};
            {
                std::lock_guard lock(mutex);
                auto &stats = statistics[std::size_t(job->lane)];
                ++stats.completed;
                stats.wait_ns += wait;
                stats.execute_ns += execute;
                if (outcome.state == State::succeeded) {
                    ++stats.succeeded;
                } else if (outcome.state == State::cancelled) {
                    ++stats.cancelled;
                } else {
                    ++stats.failed;
                }
                std::erase(active, job);
                reclassify(changes);
            }
            publish_activity(changes);
            job->promise.resolve(std::move(result));
            job->completion.ExecuteIfBound(outcome);
            changed.notify_all();
        }
        void cancel(const std::shared_ptr<Job> &job) {
            bool removed = false;
            {
                std::lock_guard lock(mutex);
                auto &queue = pending[std::size_t(job->lane)];
                auto found = std::ranges::find(queue, job);
                if (found != queue.end()) {
                    queue.erase(found);
                    removed = true;
                }
            }
            if (removed) {
                finish(job, diagnostics::cancellation_failure(), elapsed(job->enqueued), 0);
            }
        }
        bool lane_available(std::size_t index) const {
            return std::ranges::count_if(active, [index](const auto &job) {
                return std::size_t(job->lane) == index;
            }) < configuration.lanes[index].concurrency;
        }
        bool pool_available(bool cpu) const {
            const auto count = std::ranges::count_if(active, [cpu](const auto &job) {
                return (job->lane == Lane::cpu) == cpu;
            });
            return std::size_t(count) < configuration.threads[cpu ? 1 : 0];
        }
        bool available(bool cpu) const {
            if (!pool_available(cpu)) {
                return false;
            }
            if (cpu) {
                return !pending[1].empty() && lane_available(1);
            }
            for (const auto index : {0u, 2u, 3u}) {
                if (!pending[index].empty() && lane_available(index)) {
                    return true;
                }
            }
            return false;
        }
        void reclassify(ActivityChanges &changes) {
            for (std::size_t index = 0; index < pending.size(); ++index) {
                const auto reason = lane_available(index) ? WaitReason::queue : WaitReason::quota;
                for (const auto &job : pending[index]) {
                    const auto &state = job->progress.state;
                    if (state && state->transition_to(State::queued, reason, false)) {
                        changes.push_back(state);
                    }
                }
            }
        }
        std::shared_ptr<Job> take(bool cpu, ActivityChanges &changes) {
            std::size_t index = 1;
            if (!cpu) {
                for (std::size_t n = 0; n < 4; ++n) {
                    const auto candidate = turn++ % 4;
                    if (candidate != 1 && !pending[candidate].empty() && lane_available(candidate)) {
                        index = candidate;
                        break;
                    }
                }
            }
            auto &queue = pending[index];
            auto selected = queue.begin();
            const bool background_turn = foreground_runs[index] >= 3;
            auto preferred = std::ranges::find_if(queue, [&](const auto &item) {
                return (item->priority == Priority::background) == background_turn;
            });
            if (preferred != queue.end()) {
                selected = preferred;
            }
            auto job = std::move(*selected);
            queue.erase(selected);
            if (job->priority == Priority::background) {
                foreground_runs[index] = 0;
            } else {
                ++foreground_runs[index];
            }
            active.push_back(job);
            reclassify(changes);
            return job;
        }
        void suspend(const std::shared_ptr<Job> &job) {
            ActivityChanges changes;
            {
                std::lock_guard lock(mutex);
                if (++job->suspension == 1) {
                    std::erase(active, job);
                    reclassify(changes);
                }
            }
            publish_activity(changes);
            changed.notify_all();
        }
        void restore(const std::shared_ptr<Job> &job) {
            ActivityChanges changes;
            std::unique_lock lock(mutex);
            if (--job->suspension) {
                return;
            }
            const auto cpu = job->lane == Lane::cpu;
            const auto index = std::size_t(job->lane);
            changed.wait(lock, [&] {
                return pool_available(cpu) && lane_available(index);
            });
            active.push_back(job);
            reclassify(changes);
            lock.unlock();
            publish_activity(changes);
        }
        bool help(bool cpu, const std::shared_ptr<Job> &waiting, TaskId target = 0) {
            ActivityChanges changes;
            std::shared_ptr<Job> next;
            if (waiting) {
                suspend(waiting);
            }
            {
                std::lock_guard lock(mutex);
                if (target) {
                    for (auto &queue : pending) {
                        const auto found = std::ranges::find_if(queue, [target](const auto &job) {
                            return job->promise.context().id() == target;
                        });
                        if (found == queue.end()) {
                            continue;
                        }
                        const auto index = std::size_t((*found)->lane);
                        cpu = (*found)->lane == Lane::cpu;
                        if (pool_available(cpu) && lane_available(index)) {
                            next = std::move(*found);
                            queue.erase(found);
                            active.push_back(next);
                        }
                        break;
                    }
                } else if (available(cpu)) {
                    next = take(cpu, changes);
                }
                reclassify(changes);
            }
            publish_activity(changes);
            changed.notify_all();
            if (next) {
                execute(next, cpu);
            }
            if (waiting) {
                restore(waiting);
            }
            return bool(next);
        }
        bool help_batch(TaskId target) {
            if (worker_executor == this && worker_assist) {
                auto assist = worker_assist;
                return assist(target);
            }
            return help(false, {}, target);
        }
        void execute(const std::shared_ptr<Job> &job, bool cpu) {
            const auto previous_worker = worker_thread;
            worker_thread = true;
            const auto wait = elapsed(job->enqueued);
            job->promise.running();
            job->progress.running();
            const auto started = Clock::now();
            const measurement::Association association([&] {
                auto value = job->correlation;
                value.task = std::to_string(job->progress.id());
                return value;
            });
            const ExecutionScope scope(job->progress);
            auto previous_assist = std::move(worker_assist);
            auto previous_executor = worker_executor;
            auto previous_slot = std::move(worker_slot);
            worker_slot = [this, job](bool waiting) {
                if (waiting) {
                    suspend(job);
                } else {
                    restore(job);
                }
            };
            worker_executor = this;
            worker_assist = [this, cpu, job](TaskId target) {
                return help(cpu, job, target);
            };
            QCODEX_MEASURE_SCOPE(Jobs::Execute);
            QCODEX_MEASURE_QUEUE(Jobs::QueueWait, wait);
            auto result = job->promise.task().snapshot().cancel_requested
                ? tasks::Result<void>(diagnostics::cancellation_failure())
                : job->work(job->promise.context().stop_token());
            worker_assist = std::move(previous_assist);
            worker_executor = previous_executor;
            worker_slot = std::move(previous_slot);
            finish(job, std::move(result), wait, elapsed(started));
            worker_thread = previous_worker;
        }
        void run(bool cpu) {
            worker_thread = true;
            for (;;) {
                ActivityChanges changes;
                std::shared_ptr<Job> job;
                {
                    std::unique_lock lock(mutex);
                    changed.wait(lock, [&] {
                        return stopping || available(cpu);
                    });
                    if (stopping && !available(cpu)) {
                        break;
                    }
                    job = take(cpu, changes);
                }
                publish_activity(changes);
                execute(job, cpu);
            }
            worker_thread = false;
        }
        Dispatch dispatch(Lane lane, TaskContext progress, bool internal) {
            const std::weak_ptr<Impl> weak = shared_from_this();
            return [weak, lane, progress, internal](
                       std::function<void()> run, std::function<void(diagnostics::Failure)> reject) {
                if (auto owner = weak.lock()) {
                    auto failure = std::make_shared<std::function<void(diagnostics::Failure)>>(std::move(reject));
                    qcodex::jobs::TaskHandle accepted_value;
                    if (diagnostics::Failure accepted_failure;
                        !owner->enqueue(lane, [run = std::move(run)](std::stop_token) -> tasks::Result<void> {
                        run();
                        return {};
                    }, [failure](const Outcome &result) {
                        if (result.failure) {
                            (*failure)(*result.failure);
                        }
                    }, accepted_value, accepted_failure, internal, progress)) {
                        (*failure)(accepted_failure);
                    }
                } else {
                    reject(diagnostics::Failure{"executor_stopping", "Executor is unavailable"});
                }
            };
        }
        bool enqueue(Lane lane,
            Work work,
            Completion completion,
            TaskHandle &operation_output,
            diagnostics::Failure &operation_failure,
            bool internal = false,
            TaskContext progress = {}) {
            if (std::size_t(lane) >= 4 || !work) {
                diagnostics::fatal("A valid lane and work function are required");
            }
            ActivityChanges changes;
            auto job = std::make_shared<Job>();
            job->lane = lane;
            job->work = std::move(work);
            job->completion = std::move(completion);
            job->progress = progress.id() ? progress : job->promise.context();
            job->priority = job->progress.snapshot().priority;
            {
                std::lock_guard lock(mutex);
                auto &stats = statistics[std::size_t(lane)];
                if (stopping || (!internal && !accepting)) {
                    ++stats.stopping_rejections;
                    operation_failure = diagnostics::Failure{"executor_stopping", "Executor is shutting down"};
                    return false;
                }
                auto &queue = pending[std::size_t(lane)];
                if (!internal && queue.size() >= configuration.lanes[std::size_t(lane)].pending) {
                    ++stats.queue_full;
                    operation_failure = diagnostics::Failure{"queue_full", "Task queue is busy"};
                    return false;
                }
                queue.push_back(job);
                ++stats.submitted;
                const auto &state = job->progress.state;
                if (state &&
                    state->transition_to(State::queued,
                        !lane_available(std::size_t(lane)) ? WaitReason::quota : WaitReason::queue,
                        false)) {
                    changes.push_back(state);
                }
                const bool cpu = lane == Lane::cpu;
                auto &pool = workers[cpu ? 1 : 0];
                const auto count = configuration.threads[cpu ? 1 : 0];
                while (pool.size() < count) {
                    pool.emplace_back([this, cpu] {
                        run(cpu);
                    });
                }
            }
            publish_activity(changes);
            const std::weak_ptr<Impl> self = shared_from_this();
            const std::weak_ptr<Job> weak = job;
            job->promise.on_cancel([self, weak] {
                if (auto owner = self.lock()) {
                    if (auto job = weak.lock()) {
                        owner->cancel(job);
                    }
                }
            });
            {
                std::lock_guard lock(mutex);
                std::erase_if(roots, [](const auto &weak) {
                    return weak.expired();
                });
                roots.push_back(job->promise.task().view().weak_control());
            }
            changed.notify_all();
            operation_output = job->promise.task();
            return true;
        }
    };
    namespace {
        /** @brief 实际异步调用的串行恢复状态；类型擦除后统一拥有驱动、依赖及结算寿命。 */
        class Invocation final : public std::enable_shared_from_this<Invocation> {
        public:
            TaskView task;
            Dispatch dispatch;
            std::function<bool(TaskContext, detail::WorkCursor &)> step;
            std::function<void(diagnostics::Failure)> rejected;
            TaskView initial, active;
            detail::WorkCursor cursor;
            std::mutex mutex;
            bool running = false, rerun = false, finished = false;
            std::optional<diagnostics::Failure> rejection;

            void fail(diagnostics::Failure failure) {
                std::function<void(diagnostics::Failure)> publish;
                std::function<bool(TaskContext, detail::WorkCursor &)> cleanup;
                {
                    std::lock_guard lock(mutex);
                    if (finished) {
                        return;
                    }
                    if (running) {
                        rejection = std::move(failure);
                        return;
                    }
                    finished = true;
                    publish = std::move(rejected);
                    cleanup = std::move(step);
                }
                publish(std::move(failure));
            }
            void schedule() {
                auto self = shared_from_this();
                dispatch([self] {
                    self->run();
                }, [self](diagnostics::Failure failure) {
                    self->fail(std::move(failure));
                });
            }
            void cancel() {
                TaskView queued, child;
                {
                    std::lock_guard lock(mutex);
                    queued = initial;
                    child = active;
                }
                queued.cancel();
                child.cancel();
                task.resume();
            }
            void leave(bool again, bool complete = false) {
                std::function<bool(TaskContext, detail::WorkCursor &)> cleanup;
                std::function<void(diagnostics::Failure)> publish;
                std::optional<diagnostics::Failure> failure;
                {
                    std::lock_guard lock(mutex);
                    running = false;
                    if (complete || task.ready()) {
                        finished = true;
                        cleanup = std::move(step);
                        publish = std::move(rejected);
                        rejection.reset();
                    } else if (rejection) {
                        failure = std::move(rejection);
                    } else {
                        again = again || rerun;
                    }
                    rerun = false;
                }
                if (failure) {
                    fail(std::move(*failure));
                } else if (again && !complete) {
                    schedule();
                }
            }
            void run() {
                {
                    std::lock_guard lock(mutex);
                    if (finished || task.ready()) {
                        return;
                    }
                    if (running) {
                        rerun = true;
                        return;
                    }
                    running = true;
                    active = {};
                }
                auto self = shared_from_this();
                const auto shared = task.weak_control().lock();
                if (shared->boundary([self] {
                    self->schedule();
                })) {
                    leave(false);
                    return;
                }
                task.running();
                const ExecutionScope association(task);
                if (step(task, cursor)) {
                    leave(false, true);
                    return;
                }
                if (cursor.dependency.valid()) {
                    auto child = std::move(cursor.dependency);
                    cursor.dependency = {};
                    auto ready = std::move(cursor.when_ready);
                    cursor.when_ready = {};
                    {
                        std::lock_guard lock(mutex);
                        active = child;
                    }
                    task.waiting(WaitReason::dependency);
                    ready([self] {
                        self->schedule();
                    });
                    if (task.stop_token().stop_requested()) {
                        child.cancel();
                    }
                    leave(false);
                    return;
                }
                task.waiting(WaitReason::queue);
                const bool paused = shared->boundary([self] {
                    self->schedule();
                });
                leave(!paused);
            }
        };

        /** @brief 一次有界批处理的共享完成队列及认领状态，不保存领域解释。 */
        class BatchRun final : public std::enable_shared_from_this<BatchRun> {
        public:
            struct Item {
                Executor::BatchWork work;
                TaskView queued;
                bool claimed = false;
                std::optional<diagnostics::Failure> failure;
            };
            std::mutex mutex;
            std::condition_variable changed;
            std::vector<std::shared_ptr<Item>> pending;
            std::deque<std::shared_ptr<Item>> completed;
            std::stop_source cancellation;
            TaskContext parent;
            std::function<bool(TaskId)> assist;

            void cancel() {
                cancellation.request_stop();
                std::vector<TaskView> queued;
                {
                    std::lock_guard lock(mutex);
                    for (const auto &item : pending) {
                        queued.push_back(item->queued);
                    }
                }
                for (const auto &task : queued) {
                    task.cancel();
                }
                changed.notify_all();
            }
            bool execute(const std::shared_ptr<Item> &item) {
                std::function<void(std::stop_token)> work;
                {
                    std::lock_guard lock(mutex);
                    if (item->claimed) {
                        return false;
                    }
                    item->claimed = true;
                    work = std::move(item->work.run);
                }
                if (cancellation.stop_requested()) {
                    item->failure = diagnostics::cancellation_failure();
                } else {
                    const ExecutionScope association(parent);
                    work(cancellation.get_token());
                }
                // 完成可见前释放执行捕获；消费者可以立即释放来源并继续下一次预算准入。
                work = {};
                {
                    std::lock_guard lock(mutex);
                    std::erase(pending, item);
                    completed.push_back(item);
                }
                changed.notify_all();
                return true;
            }
            void reject(const std::shared_ptr<Item> &item, diagnostics::Failure failure) {
                {
                    std::lock_guard lock(mutex);
                    if (item->claimed) {
                        return;
                    }
                    item->claimed = true;
                    item->work.run = {};
                    item->failure = std::move(failure);
                    std::erase(pending, item);
                    completed.push_back(item);
                }
                changed.notify_all();
            }
            bool help() {
                TaskId target = 0;
                {
                    std::lock_guard lock(mutex);
                    const auto found = std::ranges::find_if(pending, [](const auto &value) {
                        return !value->claimed && value->queued.valid();
                    });
                    if (found != pending.end()) {
                        target = (*found)->queued.id();
                    }
                }
                return target && assist(target);
            }
        };
    }

    void Executor::launch_erased(Lane lane,
        std::string name,
        TaskView task,
        std::function<bool(TaskContext, detail::WorkCursor &)> step,
        std::function<void(diagnostics::Failure)> rejected) {
        auto invocation = std::make_shared<Invocation>();
        invocation->task = task;
        invocation->step = std::move(step);
        invocation->rejected = std::move(rejected);
        invocation->dispatch = recovery_dispatcher(lane, task);
        task.report({std::move(name)});
        const auto shared = task.weak_control().lock();
        const std::weak_ptr<Invocation> weak = invocation;
        bool cancel;
        {
            std::lock_guard lock(shared->mutex);
            shared->cancel_hook = [weak] {
                if (const auto owner = weak.lock()) {
                    owner->cancel();
                }
            };
            cancel = shared->stop.stop_requested();
        }
        retain(task);
        TaskHandle accepted;
        diagnostics::Failure failure;
        if (!launch(lane, [invocation](std::stop_token stop) -> tasks::Result<void> {
            const std::stop_callback cancel(stop, [invocation] {
                invocation->task.cancel();
            });
            invocation->run();
            return {};
        }, accepted, failure, [invocation](const Outcome &outcome) {
            if (outcome.failure) {
                invocation->fail(*outcome.failure);
            }
        }, task)) {
            invocation->fail(std::move(failure));
        } else {
            std::lock_guard lock(invocation->mutex);
            invocation->initial = accepted;
        }
        if (cancel || task.stop_token().stop_requested()) {
            invocation->cancel();
        }
    }

    bool Executor::run_batch(Lane lane,
        BatchOptions options,
        BatchCallbacks callbacks,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!options.concurrency || !callbacks.next) {
            diagnostics::fatal("A bounded batch requires positive concurrency and a producer");
        }
        auto batch = std::make_shared<BatchRun>();
        batch->parent = TaskContext::current();
        batch->assist = [owner = impl](TaskId target) {
            return owner->help_batch(target);
        };
        const std::stop_callback cancel(stop, [batch] {
            batch->cancel();
        });
        const std::stop_callback parent_cancel(batch->parent.stop_token(), [batch] {
            batch->cancel();
        });
        std::size_t active = 0;
        std::uint64_t active_bytes = 0;
        bool done = false, succeeded = true;
        const auto note_failure = [&](const diagnostics::Failure &value) {
            if (succeeded ||
                (failure.kind == diagnostics::FailureKind::cancelled &&
                    value.kind != diagnostics::FailureKind::cancelled)) {
                failure = value;
            }
            succeeded = false;
        };
        for (;;) {
            std::shared_ptr<BatchRun::Item> completed;
            bool more_ready = false;
            {
                std::lock_guard lock(batch->mutex);
                if (!batch->completed.empty()) {
                    completed = std::move(batch->completed.front());
                    batch->completed.pop_front();
                    more_ready = !batch->completed.empty();
                }
            }
            if (completed) {
                --active;
                active_bytes -= completed->work.bytes;
                if (completed->failure) {
                    note_failure(*completed->failure);
                }
                if (completed->work.complete) {
                    completed->work.complete(completed->failure, more_ready);
                    completed->work.complete = {};
                }
                continue;
            }
            if (batch->cancellation.stop_requested()) {
                done = true;
                note_failure(diagnostics::cancellation_failure());
            }
            if (!done && active < options.concurrency) {
                // 暂停只影响新准入。先结清在途项，再进入可暂停安全点，保留字节不超限。
                const auto snapshot = batch->parent.snapshot();
                if (snapshot.pause_requested && active) {
                    const detail::WorkerWait waiting;
                    if (!batch->help()) {
                        std::unique_lock lock(batch->mutex);
                        batch->changed.wait_for(lock, std::chrono::milliseconds(2), [&] {
                            return !batch->completed.empty();
                        });
                    }
                    continue;
                }
                if (callbacks.safe_point && !callbacks.safe_point()) {
                    batch->cancel();
                    continue;
                }
                const auto retained = callbacks.retained_bytes ? callbacks.retained_bytes() : 0;
                const auto used = active_bytes > options.bytes || retained > options.bytes - active_bytes
                    ? options.bytes
                    : active_bytes + retained;
                BatchWork work;
                const auto next = callbacks.next(options.bytes - used, work);
                if (next == BatchNext::done) {
                    done = true;
                } else if (next == BatchNext::ready) {
                    // 生产者可以先发布已完成成果，next 返回后的实际保留量才是本次准入依据。
                    const auto current_retained = callbacks.retained_bytes ? callbacks.retained_bytes() : 0;
                    const auto current_used =
                        active_bytes > options.bytes || current_retained > options.bytes - active_bytes
                        ? options.bytes
                        : active_bytes + current_retained;
                    if (!work.run || work.bytes > options.bytes - current_used) {
                        if (work.complete) {
                            const auto issue = diagnostics::Failure{
                                "batch_admission_exceeded", "A batch item exceeds its available byte allowance"};
                            work.complete(issue, false);
                        }
                        note_failure({"batch_admission_exceeded", "A batch item exceeds its available byte allowance"});
                        done = true;
                        continue;
                    }
                    auto item = std::make_shared<BatchRun::Item>();
                    item->work = std::move(work);
                    ++active;
                    active_bytes += item->work.bytes;
                    {
                        std::lock_guard lock(batch->mutex);
                        batch->pending.push_back(item);
                    }
                    TaskHandle accepted;
                    diagnostics::Failure rejected;
                    auto progress = batch->parent;
                    if (!impl->enqueue(lane, [batch, item](std::stop_token) -> tasks::Result<void> {
                        batch->execute(item);
                        return {};
                    }, [batch, item](const Outcome &outcome) {
                        if (outcome.failure) {
                            batch->reject(item, *outcome.failure);
                        }
                    }, accepted, rejected, true, progress)) {
                        batch->reject(item, std::move(rejected));
                    } else {
                        std::lock_guard lock(batch->mutex);
                        item->queued = accepted;
                    }
                    batch->changed.notify_all();
                    if (batch->cancellation.stop_requested()) {
                        batch->cancel();
                    }
                    continue;
                } else if (!active) {
                    note_failure({"batch_stalled", "A batch producer cannot progress without active work"});
                    done = true;
                }
            }
            if (!active) {
                return succeeded;
            }
            // 与 UE ParallelFor 的本地执行者相同，等待者认领本批排队节点，仍遵守通道和物理池额度。
            const detail::WorkerWait waiting;
            if (!batch->help()) {
                std::unique_lock lock(batch->mutex);
                batch->changed.wait(lock, [&] {
                    return !batch->completed.empty();
                });
            }
        }
    }

    Configuration Configuration::automatic() {
        const auto hardware = std::max(1u, std::thread::hardware_concurrency());
        const auto io = std::max(1u, hardware / 8);
        const auto cpu = std::max(1u, hardware - io);
        return {{io, cpu}, {{{io, io * 8}, {cpu, cpu * 8}, {io, io * 8}, {io, io * 8}}}};
    }
    Executor::Executor(Configuration configuration) : impl(std::make_shared<Impl>(configuration)) {
        for (const auto count : configuration.threads) {
            if (!count) {
                diagnostics::fatal("Physical pool capacity must be positive");
            }
        }
        for (const auto &lane : configuration.lanes) {
            if (!lane.concurrency || !lane.pending) {
                diagnostics::fatal("Worker and pending counts must be positive");
            }
        }
    }
    std::shared_ptr<memory::Budget> Executor::memory_budget() const {
        return impl->configuration.memory;
    }
    Executor::~Executor() {
        shutdown();
    }
    bool Executor::launch(Lane lane,
        Work work,
        TaskHandle &operation_output,
        diagnostics::Failure &operation_failure,
        Completion completion,
        TaskContext progress) {
        qcodex::jobs::TaskHandle validation_value;
        if (!this->impl->enqueue(lane,
                std::move(work),
                std::move(completion),
                validation_value,
                operation_failure,
                false,
                std::move(progress))) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    Dispatch Executor::dispatcher(Lane lane, TaskContext progress) {
        return impl->dispatch(lane, std::move(progress), false);
    }
    Dispatch Executor::recovery_dispatcher(Lane lane, TaskContext progress) {
        return impl->dispatch(lane, std::move(progress), true);
    }
    WorkerCounts Executor::worker_counts() const {
        std::lock_guard lock(this->impl->mutex);
        WorkerCounts result;
        for (std::size_t i = 0; i < 2; ++i) {
            result.configured[i] = this->impl->configuration.threads[i];
            result.created[i] = this->impl->workers[i].size();
        }
        for (std::size_t i = 0; i < 4; ++i) {
            result.concurrency[i] = this->impl->configuration.lanes[i].concurrency;
        }
        return result;
    }
    std::array<LaneStatistics, 4> Executor::statistics() const {
        std::lock_guard lock(this->impl->mutex);
        auto result = this->impl->statistics;
        for (std::size_t i = 0; i < 4; ++i) {
            result[i].queued = this->impl->pending[i].size();
            result[i].running = std::ranges::count_if(this->impl->active, [i](const auto &job) {
                return std::size_t(job->lane) == i;
            });
        }
        return result;
    }
    bool Executor::set_resource_limit(std::size_t count, diagnostics::Failure &failure) {
        if (!count || count > 32) {
            failure = {"invalid_resource_concurrency", "Resource concurrency must be between 1 and 32"};
            return false;
        }
        ActivityChanges changes;
        std::unique_lock lock(impl->mutex);
        if (impl->stopping) {
            failure = {"executor_stopping", "Executor is stopping"};
            return false;
        }
        impl->configuration.lanes[3].concurrency = count;
        impl->reclassify(changes);
        lock.unlock();
        publish_activity(changes);
        impl->changed.notify_all();
        return true;
    }
    void Executor::retain(TaskView task) {
        std::lock_guard lock(this->impl->mutex);
        std::erase_if(this->impl->roots, [](const auto &weak) {
            return weak.expired();
        });
        this->impl->roots.push_back(task.weak_control());
    }
    void Executor::shutdown() {
        if (worker_thread) {
            diagnostics::fatal("An executor cannot join its own worker");
        }
        std::lock_guard shutdown(this->impl->shutdown_mutex);
        std::vector<std::shared_ptr<detail::Control>> roots;
        {
            std::lock_guard lock(this->impl->mutex);
            if (this->impl->stopping) {
                return;
            }
            this->impl->accepting = false;
            for (const auto &weak : this->impl->roots) {
                if (auto state = weak.lock()) {
                    roots.push_back(std::move(state));
                }
            }
        }
        // Keep internal continuation dispatch alive while owned batches cancel and
        // publish their complete cleanup/report result, including paused batches.
        for (const auto &state : roots) {
            state->request_cancel();
        }
        for (const auto &state : roots) {
            state->wait();
        }
        {
            std::lock_guard lock(this->impl->mutex);
            this->impl->stopping = true;
        }
        this->impl->changed.notify_all();
        for (auto &pool : this->impl->workers) {
            for (auto &worker : pool) {
                if (worker.joinable()) {
                    worker.join();
                }
            }
        }
    }
    struct SerialExecutor::Shared : std::enable_shared_from_this<Shared> {
        struct Call {
            std::function<void()> run;
            std::function<void(diagnostics::Failure)> reject;
        };
        Dispatch executor;
        std::mutex mutex;
        std::deque<Call> queue;
        bool active = false;
        explicit Shared(Dispatch value) : executor(std::move(value)) {}
        void pump() {
            Call call;
            {
                std::lock_guard lock(mutex);
                if (active || queue.empty()) {
                    return;
                }
                active = true;
                call = std::move(queue.front());
                queue.pop_front();
            }
            auto self = shared_from_this();
            executor([self, run = std::move(call.run)] {
                run();
                self->finished();
            }, [self, reject = std::move(call.reject)](diagnostics::Failure error) {
                reject(std::move(error));
                self->finished();
            });
        }
        void finished() {
            {
                std::lock_guard lock(mutex);
                active = false;
            }
            pump();
        }
    };
    SerialExecutor::SerialExecutor(Dispatch dispatch) : shared(std::make_shared<Shared>(std::move(dispatch))) {}
    Dispatch SerialExecutor::dispatcher() const {
        return [self = shared](std::function<void()> run, std::function<void(diagnostics::Failure)> reject) {
            {
                std::lock_guard lock(self->mutex);
                self->queue.push_back({std::move(run), std::move(reject)});
            }
            self->pump();
        };
    }

}
