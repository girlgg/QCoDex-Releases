#pragma once
#include <qcodex/delegates/event.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <chrono>
#include <memory>
#include <optional>
#include <source_location>
#include <vector>

namespace qcodex::application {
    /** @brief 通知的显示状态，由操作拥有者报告任务终态。 */
    enum class NotificationState {
        active,
        succeeded,
        failed,
        cancelled,
        information,
        warning
    };

    /** @brief 无需跟踪进度的一次性消息级别。 */
    enum class NotificationLevel {
        information,
        warning,
        error
    };

    /** @brief 读端转发给操作拥有者的请求。 */
    enum class NotificationAction {
        cancel,
        pause,
        resume
    };

    /** @brief 当前业务阶段的实际计数和可选的总进度估计。 */
    struct NotificationProgress {
        std::string stage_id;
        localization::Text detail;
        std::string unit;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::uint32_t stage = 0, stages = 0;
        /// @brief 活动期间为 0–99，失败和取消保留最后报告的值。
        std::optional<unsigned> estimated_percent;
        /// @brief 可选阶段起点，前端据此显示耗时，无需后台发送计时心跳。
        std::optional<std::chrono::steady_clock::time_point> stage_started;
        bool operator==(const NotificationProgress &) const = default;
    };

    /** @brief 操作拥有者报告的等待和暂停状态。 */
    struct NotificationActivity {
        bool waiting = false, paused = false, pause_requested = false;
        bool operator==(const NotificationActivity &) const = default;
    };

    /** @brief 在请求线程调用的可选操作委托。操作拥有者负责执行、确认和最终结算。 */
    struct NotificationActions {
        delegates::Delegate<void()> cancel, pause, resume;
    };

    /** @brief 一次更新可替换进度和操作，或单独补充详情、计数和活动状态。 */
    struct NotificationUpdate {
        std::optional<NotificationProgress> progress;
        std::optional<localization::Text> detail;
        std::optional<std::pair<std::uint64_t, std::optional<std::uint64_t>>> count;
        std::optional<NotificationActivity> activity;
        std::optional<NotificationActions> actions;
        /// @brief 同步操作拥有者从其他入口收到的取消请求，无需重发委托。
        bool cancelling = false;
    };

    /** @brief 操作拥有者给出的结算报告。默认成功，可附带失败诊断或取消事实。 */
    struct NotificationOutcome {
        localization::Text detail;
        std::optional<diagnostics::Failure> failure;
        bool cancelled = false;
    };

    /** @brief 通知在某一时刻的只读值，由前端独立持有。 */
    struct NotificationSnapshot {
        std::uint64_t id = 0;
        localization::Text title;
        NotificationState state = NotificationState::active;
        NotificationProgress progress;
        NotificationActivity activity;
        std::optional<diagnostics::Failure> failure;
        bool cancel_requested = false, cancellable = false, pausable = false, resumable = false;
        bool active() const {
            return state == NotificationState::active;
        }
    };

    struct NotificationRecord;
    /** @brief 可复制的任务写入句柄，允许后台回调更新。结算后忽略迟到更新。 */
    class NotificationTask final {
    public:
        NotificationTask() = default;
        explicit operator bool() const;
        std::uint64_t id() const;
        bool cancellation_requested() const;
        void update(NotificationUpdate) const;
        void finish(NotificationOutcome = {}, std::source_location = std::source_location::current()) const;

    private:
        friend class NotificationCenter;
        explicit NotificationTask(std::shared_ptr<NotificationRecord>);
        std::shared_ptr<NotificationRecord> record;
    };

    /** @brief 应用级通知服务。显示历史最多保留 100 条，移除显示无须操作委托。 */
    class NotificationCenter final {
    public:
        static void Initialize();
        static void Shutdown();
        static void post(NotificationLevel, localization::Text, std::source_location = std::source_location::current());
        static NotificationTask begin(localization::Text title, NotificationActions = {});
        /// @brief 在变更线程的状态锁之外广播通知身份，回调应快速返回。
        static delegates::SubscriptionView<void(std::uint64_t)> OnChanged();
        static std::optional<NotificationSnapshot> snapshot(std::uint64_t id);
        static std::vector<NotificationSnapshot> snapshots();
        static void request(std::uint64_t id, NotificationAction);
        static void dismiss(std::uint64_t id);
        static void clear_finished();
    };
}
