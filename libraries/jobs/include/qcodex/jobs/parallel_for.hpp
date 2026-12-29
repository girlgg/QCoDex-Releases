#pragma once
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace qcodex::jobs {
    /** @brief 同步处理独立的 CPU 条目，调用线程参与，返回前收回本批线程。
     * @param[in] limit 本批最大并行数，包括调用线程。
     * @param[in] work 按索引写入各自的独立结果，失败写入该项诊断。不得等待调用方所在队列。
     * @note 失败后停止取新项，按输入顺序报告最早的失败；取消优先。调用方只在全批成功时发布。
     */
    template<class Function>
    bool parallel_for(std::size_t count,
        std::size_t limit,
        const Function &work,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        std::atomic_size_t next{};
        std::mutex error_mutex;
        std::size_t first = count;
        std::exception_ptr exception;
        const auto run = [&] {
            while (!cancel.stop_requested()) {
                const auto index = next.fetch_add(1, std::memory_order_relaxed);
                if (index >= count) {
                    return;
                }
                diagnostics::Failure issue;
                std::exception_ptr thrown;
                try {
                    if (work(index, issue)) {
                        continue;
                    }
                } catch (...) {
                    thrown = std::current_exception();
                }
                next.store(count, std::memory_order_relaxed);
                const std::lock_guard lock(error_mutex);
                if (index < first) {
                    first = index;
                    failure = std::move(issue);
                    exception = thrown;
                }
                return;
            }
        };
        const auto lanes = std::min({count, limit, std::size_t(std::thread::hardware_concurrency())});
        std::vector<std::jthread> workers;
        for (std::size_t i = 1; i < lanes; ++i) {
            workers.emplace_back(run);
        }
        run();
        workers.clear();
        if (exception) {
            std::rethrow_exception(exception);
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return first == count;
    }
}
