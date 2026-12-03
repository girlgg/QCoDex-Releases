#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/delegates/event.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace qcodex::jobs {
    using TaskId = std::uint64_t;
    /**
     * @brief Jobs 的执行状态；领域报告中的已提交成果不会因任务失败而丢弃。
     */
    enum class State {
        queued,
        running,
        succeeded,
        failed,
        cancelled
    };
    /**
     * @brief 前台与后台调度优先级，作用于排队次序。
     */
    enum class Priority {
        foreground,
        background
    };
    /**
     * @brief 任务尚未占用执行线程或暂停时的等待原因。
     */
    enum class WaitReason {
        none,
        dependency,
        queue,
        quota,
        paused
    };
    /**
     * @brief 不消费结果值的任务结算摘要。
     */
    struct Outcome {
        State state = State::queued;
        std::optional<diagnostics::Failure> failure;
    };
    /**
     * @brief 任务阶段进度；completed/total 的单位由 unit 明确，total 可未知。
     */
    struct Progress {
        std::string stage_id;
        localization::Text detail;
        std::string unit;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::uint32_t stage = 0, stages = 0;
    };
    /**
     * @brief 实际操作的具名子步骤及其最新进度。
     */
    struct Step {
        std::string id;
        localization::Text name;
        Progress progress;
    };
    /**
     * @brief 可复制的任务观察快照，包含取消请求、终态诊断及以毫秒计的时间分布。
     */
    struct Snapshot {
        Priority priority = Priority::foreground;
        TaskId id = 0, parent = 0;
        State state = State::queued;
        WaitReason waiting = WaitReason::queue;
        bool cancel_requested = false, pause_requested = false, paused = false, pausable = false;
        Progress progress;
        std::vector<Step> steps;
        std::optional<diagnostics::Failure> failure;
        double elapsed_ms = 0, queued_ms = 0, dependency_ms = 0, quota_ms = 0, active_ms = 0, paused_ms = 0;
        bool active() const {
            return state == State::queued || state == State::running;
        }
    };
    /**
     * @brief 接受执行或拒绝回调的异步分发合同。
     * @note 必须排队，包括依赖已经结算时；拒绝时必须调用 reject，避免关闭期间 Future 永不结算。
     */
    using Dispatch = std::function<void(std::function<void()>, std::function<void(diagnostics::Failure)>)>;
    /**
     * @brief 任务观察订阅的 RAII 所有者；reset 使排队观察失效，不等待已开始的回调。
     */
    class Subscription {
    public:
        Subscription() = default;
        explicit Subscription(std::shared_ptr<std::atomic_bool> live, delegates::Connection connection = {})
            : live(std::move(live)), connection(std::move(connection)) {}
        Subscription(Subscription &&) = default;
        Subscription &operator=(Subscription &&other) noexcept {
            if (this != &other) {
                reset();
                live = std::move(other.live);
                connection = std::move(other.connection);
            }
            return *this;
        }
        Subscription(const Subscription &) = delete;
        ~Subscription() {
            reset();
        }
        void reset() {
            if (live) {
                live->store(false);
            }
            live.reset();
            connection.Disconnect();
        }

    private:
        std::shared_ptr<std::atomic_bool> live;
        delegates::Connection connection;
    };
}
