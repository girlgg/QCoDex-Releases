#pragma once
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <limits>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace qcodex::asset_readers::ff25 {
    /** @brief 工作线程只入队进度，协调读取线程在锁外串行调用原有进度回调。 */
    template<class Progress> class ReadProgress final {
    public:
        void push(const Progress &value) {
            const std::lock_guard lock(mutex);
            pending.push_back(value);
        }
        template<class Sink> void publish(const Sink &sink) {
            std::vector<Progress> ready;
            {
                const std::lock_guard lock(mutex);
                ready.swap(pending);
            }
            if (sink) {
                for (const auto &value : ready) {
                    sink(value);
                }
            }
        }
        /** @brief 串行交付可重入进度；回调在锁外执行，其余工作线程只追加事件。 */
        template<class Sink> void dispatch(const Progress &value, const Sink &sink) {
            {
                const std::lock_guard lock(mutex);
                pending.push_back(value);
                if (dispatching) {
                    return;
                }
                dispatching = true;
            }
            for (;;) {
                std::vector<Progress> ready;
                {
                    const std::lock_guard lock(mutex);
                    ready.swap(pending);
                    if (ready.empty()) {
                        dispatching = false;
                        return;
                    }
                }
                if (sink) {
                    for (const auto &item : ready) {
                        sink(item);
                    }
                }
            }
        }

    private:
        std::mutex mutex;
        std::vector<Progress> pending;
        bool dispatching = false;
    };

    /// @brief 当前同步读取占用的外层并行宽度；子读取据此分摊可用逻辑处理器。
    inline thread_local std::size_t parallel_read_width = 1;

    /** @brief 同步分派独立读取并在返回前结清全部线程；嵌套读取分摊可用处理器，不逐项排队等待。
     * @param[in] work 接收独立序号、联合取消令牌和该项诊断；不得访问其他项的可变输出。
     * @param[in] pump 在调用线程交付排队的进度，不在工作锁内执行回调。
     * @param[in] worker_limit 调用方允许的最大并发读取数，至少为 1。
     * @note 一项失败取消兄弟读取，优先报告真实失败；线程边界异常在结清后交回原调用边界。
     */
    template<class Work, class Pump>
    bool read_parallel(std::size_t count,
        std::stop_token stop,
        Work work,
        Pump pump,
        diagnostics::Failure &failure,
        std::size_t worker_limit = (std::numeric_limits<std::size_t>::max)()) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!count) {
            return true;
        }
        if (count == 1) {
            const bool ready = work(0, stop, failure);
            pump();
            return ready;
        }
        const auto capacity = std::max<std::size_t>(1, std::thread::hardware_concurrency());
        const auto width = parallel_read_width;
        const auto available = std::max<std::size_t>(1, capacity / width);
        const auto workers_count = std::min({count, std::max<std::size_t>(1, worker_limit), available});
        std::stop_source cancelled;
        std::stop_callback cancel(stop, [&] {
            cancelled.request_stop();
        });
        std::atomic_size_t next = 0, active = workers_count;
        std::vector<diagnostics::Failure> failures(count);
        std::vector<std::uint8_t> succeeded(count);
        std::vector<std::exception_ptr> exceptions(workers_count);
        std::mutex mutex;
        std::condition_variable changed;
        std::optional<measurement::Correlation> parent;
        measurement::Association capture([&] {
            parent = measurement::correlation();
            return *parent;
        });
        std::vector<std::jthread> workers;
        workers.reserve(workers_count);
        for (std::size_t worker = 0; worker < workers_count; ++worker) {
            workers.emplace_back([&, worker] {
                parallel_read_width = width * workers_count;
                measurement::Association association([&] {
                    return parent.value_or(measurement::Correlation{});
                });
                QCODEX_MEASURE_SCOPE(Ff25::ParallelReadWorker);
                try {
                    while (!cancelled.stop_requested()) {
                        const auto index = next.fetch_add(1);
                        if (index >= count) {
                            break;
                        }
                        succeeded[index] = work(index, cancelled.get_token(), failures[index]);
                        if (!succeeded[index]) {
                            cancelled.request_stop();
                        }
                    }
                } catch (...) {
                    exceptions[worker] = std::current_exception();
                    cancelled.request_stop();
                }
                active.fetch_sub(1);
                changed.notify_one();
            });
        }
        while (active.load()) {
            pump();
            std::unique_lock lock(mutex);
            changed.wait_for(lock, std::chrono::milliseconds(10), [&] {
                return active.load() == 0;
            });
        }
        workers.clear();
        pump();
        for (const auto &exception : exceptions) {
            if (exception) {
                std::rethrow_exception(exception);
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        for (std::size_t index = 0; index < count; ++index) {
            if (!succeeded[index] && !failures[index].code.empty() &&
                failures[index].kind != diagnostics::FailureKind::cancelled) {
                failure = std::move(failures[index]);
                return false;
            }
        }
        if (cancelled.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25
