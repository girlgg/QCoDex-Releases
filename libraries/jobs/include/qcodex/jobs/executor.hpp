#pragma once
#include <qcodex/localization/message.hpp>

#include <qcodex/memory/budget.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <optional>
#include <qcodex/tasks/result.hpp>
#include <qcodex/jobs/task.hpp>

namespace qcodex::jobs {
    /**
     * @brief 应用异步边界对普通领域报告的终态映射；默认普通返回值表示成功。
     * @note 应用可为自己的报告显式特化，报告载荷与已提交成果始终保留。
     */
    template<class T> struct CompletionTraits {
        static std::optional<diagnostics::Failure> failure(const T &) {
            return {};
        }
    };

    namespace detail {
        template<class F> decltype(auto) invoke_work(F &work, TaskContext &context) {
            if constexpr (std::invocable<F &>) {
                return std::invoke(work);
            } else {
                return std::invoke(work, context);
            }
        }
        template<class F> using WorkReturn = decltype(invoke_work(std::declval<F &>(), std::declval<TaskContext &>()));
        template<class T> CompletionPolicy<T> completion_policy() {
            if constexpr (std::is_void_v<T>) {
                return {};
            } else {
                return [](const tasks::Result<T> &result) {
                    return CompletionTraits<T>::failure(result.value());
                };
            }
        }
    }

    /**
     * @brief 共享 Executor 的执行通道；resource 在阻塞 IO 池上增加资源准入约束。
     */
    enum class Lane {
        io,
        cpu,
        backend,
        resource
    };

    /**
     * @brief 通道并发上限与普通新工作等待队列容量，均须大于 0。
     */
    struct LaneConfig {
        std::size_t concurrency = 1;
        std::size_t pending = 4;
    };

    /**
     * @brief 各执行通道的配置；automatic 根据可用逻辑处理器生成默认值。
     */
    struct Configuration {
        /// @brief 阻塞 IO、CPU 两个物理线程池的容量，均须大于 0。
        std::array<std::size_t, 2> threads{1, 1};
        std::array<LaneConfig, 4> lanes;

        std::shared_ptr<memory::Budget> memory;

        static Configuration automatic();
    };

    /**
     * @brief 物理池容量、已创建线程数及各通道并发上限。
     */
    struct WorkerCounts {
        std::array<std::size_t, 2> configured{}, created{};
        std::array<std::size_t, 4> concurrency{};
    };

    /**
     * @brief 通道累计结算计数和纳秒时间；queued/running 为查询时的瞬时数量。
     */
    struct LaneStatistics {
        /// @note 累计已结算工作时间；Work 用时不含 Completion 回调，queued/running 为 statistics() 查询时的瞬时值。
        std::uint64_t submitted = 0, completed = 0, succeeded = 0, failed = 0, cancelled = 0, queue_full = 0,
                      stopping_rejections = 0;
        std::uint64_t wait_ns = 0, execute_ns = 0;
        std::size_t queued = 0, running = 0;
    };

    /**
     * @brief 共享 CPU / 阻塞 IO 池，拥有排队、准入、取消及依赖投递。
     */
    class Executor final {
    public:
        using Work = std::function<tasks::Result<void>(std::stop_token)>;
        /// @note Completion 执行一次，在队列锁外调用，且不能阻塞 worker。
        using Completion = delegates::Delegate<void(const Outcome &)>;

        explicit Executor(Configuration configuration = Configuration::automatic());

        ~Executor();
        /// @brief 装配端注入的通用资源预算，不携带业务或设备语义。
        std::shared_ptr<memory::Budget> memory_budget() const;

        Executor(const Executor &) = delete;

        Executor &operator=(const Executor &) = delete;

        /**
         * @brief 接受后台工作并成功发布句柄；false 时由诊断解释拒绝原因。
         */
        bool launch(Lane lane,
            Work work,
            TaskHandle &operation_output,
            diagnostics::Failure &operation_failure,
            Completion completion = {},
            TaskContext progress = {});

        Dispatch dispatcher(Lane lane, TaskContext progress = {});

        /// @note 普通后台函数与持有的可恢复工作共用实际执行路径。
        template<class F>
        auto launch(Lane lane,
            std::string name,
            F work,
            Priority priority = Priority::foreground,
            detail::CompletionPolicy<typename detail::Value<detail::WorkReturn<F>>::type> policy =
                detail::completion_policy<typename detail::Value<detail::WorkReturn<F>>::type>()) {
            using T = typename detail::Value<detail::WorkReturn<F>>::type;
            Promise<T> promise(std::move(policy));
            promise.context().priority(priority);
            return launch_into(std::move(promise), lane, std::move(name), std::move(work));
        }

        /// @note 外部异步适配可恢复已有发布端；普通函数不需要创建 Promise。
        template<class T, class F> Task<T> launch_into(Promise<T> promise, Lane lane, std::string name, F work) {
            using R = detail::WorkReturn<F>;
            promise.context().inherit_current();
            auto task = promise.task();
            if (task.ready()) {
                return task;
            }
            promise.allow_pause();
            if constexpr (std::same_as<R, jobs::Work<T>>) {
                auto invocation = [promise, work = std::move(work), resumable = std::optional<R>{}](
                                      TaskContext context, detail::WorkCursor &cursor) mutable {
                    if (!resumable) {
                        resumable.emplace(detail::invoke_work(work, context));
                    }
                    if (!resumable->resume(cursor)) {
                        return false;
                    }
                    auto result = resumable->result();
                    resumable.reset();
                    promise.resolve(std::move(result));
                    return true;
                };
                // 可恢复帧可以移动且不可复制，擦除适配器由共享持有者保持一次实际调用。
                auto shared_invocation = std::make_shared<decltype(invocation)>(std::move(invocation));
                launch_erased(lane,
                    std::move(name),
                    task.view(),
                    [shared_invocation](TaskContext context, detail::WorkCursor &cursor) {
                    return (*shared_invocation)(std::move(context), cursor);
                },
                    [promise](diagnostics::Failure failure) {
                    promise.resolve(std::move(failure));
                });
            } else {
                auto invocation = std::make_shared<F>(std::move(work));
                launch_erased(lane,
                    std::move(name),
                    task.view(),
                    [promise, invocation](TaskContext context, detail::WorkCursor &) {
                    if (context.stop_token().stop_requested()) {
                        promise.resolve(diagnostics::cancellation_failure());
                    } else if constexpr (std::is_void_v<R>) {
                        detail::invoke_work(*invocation, context);
                        promise.resolve({});
                    } else {
                        promise.resolve(detail::invoke_work(*invocation, context));
                    }
                    return true;
                },
                    [promise](diagnostics::Failure failure) {
                    promise.resolve(std::move(failure));
                });
            }
            return task;
        }

        /** @brief 流式批处理的下一项状态；blocked 表示须先消费已准入成果。 */
        enum class BatchNext {
            ready,
            blocked,
            done
        };

        /**
         * @brief 一项普通工作及其串行完成消费；bytes 为执行及待消费期间持有的字节额度。
         * @note complete 始终调用一次；调度拒绝或未执行取消由 failure 说明，more_ready 表示还有可立即消费的完成项。
         */
        struct BatchWork {
            std::uint64_t bytes = 0;
            std::function<void(std::stop_token)> run;
            std::function<void(const std::optional<diagnostics::Failure> &failure, bool more_ready)> complete;
        };

        /** @brief 单次批处理的并发和字节上限，不修改共享池配置。 */
        struct BatchOptions {
            std::size_t concurrency = 1;
            std::uint64_t bytes = 0;
        };

        /**
         * @brief 调用线程拥有的流式生产、保留额度观察和安全点。
         * @note next、complete、retained_bytes 和 safe_point 串行执行；只有 BatchWork::run 并行。
         * next 可发布已完成成果释放保留额度；返回 done 后仍会消费全部已准入项。
         */
        struct BatchCallbacks {
            std::function<BatchNext(std::uint64_t available_bytes, BatchWork &)> next;
            std::function<std::uint64_t()> retained_bytes;
            std::function<bool()> safe_point;
        };

        /**
         * @brief 有界地生产、执行和串行消费普通工作，完成后才返回。
         * @note 等待期间让出调用者的逻辑准入，并帮助执行本批排队项，避免同池或跨池相互等待耗尽 worker。
         * 取消停止新准入并结清全部已准入项；领域发布和诊断由回调决定。
         * @retval false 调度拒绝、取消或生产停滞；已经完成的领域成果不被撤销。
         */
        bool run_batch(Lane lane,
            BatchOptions options,
            BatchCallbacks callbacks,
            diagnostics::Failure &failure,
            std::stop_token stop = {});

        /// @note 资源准备在共享阻塞 IO 池上限制准入；物理 HTTP 请求准入由 HttpModule 单独拥有。
        bool set_resource_limit(std::size_t workers, diagnostics::Failure &);

        WorkerCounts worker_counts() const;

        std::array<LaneStatistics, 4> statistics() const;

        /**
         * @brief 拒绝新工作，取消排队及运行工作，然后等待全部 worker 退出。
         * @warning 仅由所有者线程调用，不能在本 Executor 的 worker 内调用。
         */
        void shutdown();

    private:
        void launch_erased(Lane lane,
            std::string name,
            TaskView task,
            std::function<bool(TaskContext, detail::WorkCursor &)> step,
            std::function<void(diagnostics::Failure)> rejected);
        Dispatch recovery_dispatcher(Lane, TaskContext);

        void retain(TaskView);

        friend class TaskScope;
        struct Impl;
        std::shared_ptr<Impl> impl;
    };

    /**
     * @brief 服务持有的后台启动范围，一次绑定 Executor、通道与准入配置。
     * @note 排队、运行及暂停均占用准入名额。析构会取消并结清借用服务的工作；声明次序须早于所借用状态的析构。
     */
    class TaskScope final {
    public:
        /**
         * @brief 服务级并发名额；limit 为 0 时不设置额外限制，busy 用于拒绝诊断。
         */
        struct Admission {
            std::size_t limit = 0;
            diagnostics::Failure busy{"task_busy", "A task is already active"};
        };

        TaskScope(Executor &executor, Lane lane) : TaskScope(executor, lane, Admission{}) {}

        TaskScope(Executor &executor, Lane lane, Admission admission)
            : executor(executor), lane(lane), admission(std::move(admission)) {}

        ~TaskScope() {
            shutdown();
        }

        /// @brief 停止接收新任务并在锁外请求取消，让事件循环能继续工作。析构仍等待全部任务结算。
        void request_shutdown() {
            std::vector<TaskView> tasks;
            {
                std::lock_guard lock(mutex);
                if (closing) {
                    return;
                }
                closing = true;
                tasks = active;
            }
            for (const auto &task : tasks) {
                task.cancel();
            }
        }

        /// @brief 检查当前托管任务是否全部结算，不消费结果。关闭后不再接收新任务。
        bool idle() const {
            std::lock_guard lock(mutex);
            for (const auto &task : active) {
                if (!task.ready()) {
                    return false;
                }
            }
            return true;
        }

        void shutdown() {
            request_shutdown();
            std::vector<TaskView> tasks;
            {
                std::lock_guard lock(mutex);
                tasks = active;
            }
            for (const auto &task : tasks) {
                task.wait();
            }
        }

        /** @brief 在排队前非阻塞预留通用资源；调用方移动租约给实际工作缓冲持有者。
         * @note 拒绝时不排队、不等待；调用方可先等待已有子任务结算，或返回预算诊断。
         */
        bool admit_resources(std::uint64_t bytes, memory::Lease &lease, diagnostics::Failure &failure) const {
            const auto budget = executor.memory_budget();
            if (!budget) {
                failure = {"memory_budget_unavailable", "No resource budget was injected"};
                return false;
            }
            return budget->reserve(bytes, lease, failure);
        }

        /** @brief 托管真正外部异步根任务；关闭范围会取消并等待它，不消费结果。 */
        void manage(TaskView task) const {
            executor.retain(task);
            bool reject;
            {
                std::lock_guard lock(mutex);
                std::erase_if(active, [](const auto &value) {
                    return value.ready();
                });
                reject = closing;
                if (!reject) {
                    active.push_back(task);
                }
            }
            if (reject) {
                task.cancel();
            }
        }

        template<class F>
        auto launch(std::string name,
            F work,
            Priority priority = Priority::foreground,
            detail::CompletionPolicy<typename detail::Value<detail::WorkReturn<F>>::type> policy =
                detail::completion_policy<typename detail::Value<detail::WorkReturn<F>>::type>()) const {
            using R = detail::WorkReturn<F>;
            using T = typename detail::Value<R>::type;
            Promise<T> promise(std::move(policy));
            promise.context().priority(priority);
            auto task = promise.task();
            std::optional<diagnostics::Failure> rejection;
            {
                std::lock_guard lock(mutex);
                std::erase_if(active, [](const auto &value) {
                    return value.ready();
                });
                if (closing || (admission.limit && active.size() >= admission.limit)) {
                    rejection = closing ? diagnostics::Failure{"executor_stopping", "Task scope is shutting down"}
                                        : admission.busy;
                } else {
                    active.push_back(task.view());
                }
            }
            if (rejection) {
                promise.resolve(*rejection);
                return task;
            }
            return executor.launch_into(std::move(promise), lane, std::move(name), std::move(work));
        }

    private:
        Executor &executor;
        Lane lane;
        Admission admission;
        mutable std::mutex mutex;
        mutable std::vector<TaskView> active;
        bool closing = false;
    };

    /**
     * @brief 在共享池上按序执行工作；等待前序操作时不占 worker，不保证固定线程。
     */
    class SerialExecutor final {
    public:
        explicit SerialExecutor(Dispatch);

        Dispatch dispatcher() const;

    private:
        struct Shared;
        std::shared_ptr<Shared> shared;
    };
}
