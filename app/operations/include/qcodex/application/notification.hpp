#include <source_location>
#pragma once
#include <qcodex/delegates/event.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace qcodex::application {
    /** @brief 通知自己的显示终态，与执行器和后台任务身份无关。 */
    enum class NotificationState {
        active,
        succeeded,
        failed,
        cancelled,
        information,
        warning
    };

    /** @brief 当前业务阶段的实际计数；total 缺失表示总量未知，不推算跨阶段百分比。 */
    struct NotificationProgress {
        std::string stage_id;
        localization::Text detail;
        std::string unit;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
        std::uint32_t stage = 0, stages = 0;
    };
    /** @brief 已观察到的业务子步骤，仅用于详情显示。 */
    struct NotificationStep {
        std::string id;
        localization::Text name;
        NotificationProgress progress;
    };
    /** @brief 可选的操作活动事实；时间单位为毫秒，不参与通知成功判定。 */
    struct NotificationActivity {
        bool waiting = false, paused = false, pause_requested = false;
        /// @brief 活动时间仍在增长；结算事实可先于业务通知终态到达并停止外推。
        bool timing_active = false;
        std::string wait_reason;
        double queued_ms = 0, dependency_ms = 0, quota_ms = 0, active_ms = 0, paused_ms = 0;
        std::vector<NotificationStep> steps;
    };
    /** @brief 活动资源传输，received / total 为字节，rate 为最近一秒的 B/s。 */
    struct Transfer {
        localization::Text name;
        std::string key;
        std::uint64_t received = 0;
        std::optional<std::uint64_t> total;
        double rate = 0;
    };
    /** @brief 线程安全通知的独立只读快照，revision 仅表示通知内容变化。 */
    struct NotificationSnapshot {
        std::uint64_t id = 0, revision = 0;
        localization::Text title;
        NotificationState state = NotificationState::active;
        NotificationProgress progress;
        NotificationActivity activity;
        std::optional<diagnostics::Failure> failure;
        /// @brief 可选的应用文档身份，不与来源键或执行器任务 ID 混用。
        std::string document_id;
        std::uint64_t document_generation = 0;
        bool cancel_requested = false, cancellable = false, pausable = false, resumable = false;
        bool progress_notification = true;
        double elapsed_ms = 0;
        bool active() const {
            return state == NotificationState::active;
        }
    };
    class NotificationCenter;
    /**
     * @brief 可从任意线程直接更新的通知句柄；创建即登记，不需要后台任务或附加根任务。
     * @note 更新在状态锁外广播身份变更；订阅者可读取最新快照。终态后忽略迟到进度。
     * 操作委托在锁外、请求调用线程执行，拥有者负责实际取消、暂停及最终报告。
     */
    class Notification final {
    public:
        /// @brief 创建即显示的进度通知，返回句柄由实际操作拥有者保存和结算。
        static std::shared_ptr<Notification> CreateProgress(localization::Text title);
        /// @brief 直接发布普通信息，不创建执行任务。
        static void Info(localization::Text message);
        /// @brief 直接发布普通警告，不创建执行任务。
        static void Warning(localization::Text message, std::source_location = std::source_location::current());
        /// @brief 直接发布错误文字或结构化诊断，不创建执行任务。
        static void Error(localization::Text message, std::source_location = std::source_location::current());
        static void Error(diagnostics::Failure, std::source_location = std::source_location::current());
        NotificationSnapshot Snapshot() const;
        void SetDetail(localization::Text);
        void SetProgress(std::uint64_t completed, std::optional<std::uint64_t> total = {});
        void SetStage(localization::Text, std::optional<std::pair<std::uint64_t, std::uint64_t>> = {});
        void UpdateProgress(NotificationProgress);
        /// @brief 更新调度事实，保留已经报告的业务子步骤。
        void SetActivity(NotificationActivity);
        /// @brief 更新具名业务子步骤；最多保留 100 个身份，终态后忽略。
        void UpdateStep(NotificationStep);
        /// @brief 持有活动来源的订阅；替换或通知结算时断开，不等待已开始的回调。
        void SetActivitySubscription(delegates::Connection);
        void SetCancelAction(delegates::Delegate<void()>);
        /// @brief 登记实际可用的暂停 / 恢复能力；确认状态由操作拥有者通过 SetActivity 更新。
        void SetPauseActions(delegates::Delegate<void()> pause, delegates::Delegate<void()> resume);
        void RequestCancel();
        /// @brief 操作拥有者从其他入口请求取消时同步显示状态，不再次执行取消委托。
        void SetCancellationRequested();
        void RequestPause();
        void RequestResume();
        void Complete(localization::Text detail = {});
        void Fail(diagnostics::Failure,
            localization::Text detail = {},
            std::source_location = std::source_location::current());
        void Cancelled(localization::Text detail = {});
        void SetDocument(std::string id, std::uint64_t generation);
        void Stream(std::size_t resource,
            localization::Text name,
            std::string key,
            std::uint64_t received,
            std::optional<std::uint64_t> total);
        void ResourceFinished(std::size_t resource);
        std::vector<Transfer> Transfers() const;

    private:
        friend class NotificationCenter;
        Notification(std::uint64_t id, localization::Text title);
        void Changed();
        void Publish(bool finished = false);
        void Finish(NotificationState, std::optional<diagnostics::Failure>, localization::Text);
        mutable std::mutex mutex;
        NotificationSnapshot value;
        delegates::Connection activity_subscription;
        std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
        std::chrono::steady_clock::time_point activity_updated = started;
        delegates::Delegate<void()> cancel_action, pause_action, resume_action;
        struct StreamState {
            Transfer wire;
            std::deque<std::pair<std::chrono::steady_clock::time_point, std::uint64_t>> samples;
        };
        std::map<std::size_t, StreamState> streams;
    };
    /**
     * @brief 进程唯一通知中心，应用初始化 / 关闭一次，前端只读取通知状态。
     * @note 关闭显示或清除历史不调用操作委托，不取消业务；最多保留 100 条完成通知。
     */
    class NotificationCenter final {
    public:
        static void Initialize();
        static void Shutdown();
        /** @brief 在变更调用线程、状态锁外通知受影响身份；移除后 Find 返回空。回调不得阻塞。 */
        static delegates::SubscriptionView<void(std::uint64_t)> OnChanged();
        /// @brief 只查找仍登记的通知；迟到更新不会重新登记。
        static std::shared_ptr<Notification> Find(std::uint64_t id);
        static std::vector<std::shared_ptr<Notification>> Entries();
        static void Dismiss(std::uint64_t id);
        static void ClearFinished();

    private:
        friend class Notification;
        static std::shared_ptr<Notification> Create(localization::Text, bool progress = true);
    };
}
