#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/asset/stream_progress.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
namespace qcodex::desktop {
    /// @brief 当前操作通知的原位显示快照；无通知时返回空映射，不轮询后台任务。
    /** @brief 预览通知仅供文档进度订阅，通知中心列表不重复投影其内部详情或失败。 */
    std::shared_ptr<application::Notification> create_preview_notification(localization::Text);
    QVariantMap notification_progress(const std::shared_ptr<application::Notification> &);

    void observe_stream(const std::shared_ptr<application::Notification> &,
        std::size_t,
        localization::Text,
        const asset::StreamProgress &);
    asset::StreamProgressSink stream_observer(std::shared_ptr<application::Notification>, std::size_t, std::string);
    jobs::Dispatch gui_dispatcher(QObject *);
    /** @brief 在 GUI 队列单次消费结果；接收对象关闭后仅释放回调，不在拒绝线程更新 Qt 状态。 */
    template<class T, class F> void consume_gui(const jobs::Task<T> &task, QObject *target, F callback) {
        const QPointer<QObject> guard(target);
        task.when_ready([task, guard, dispatch = gui_dispatcher(target), callback = std::move(callback)]() mutable {
            dispatch([task, guard, callback = std::move(callback)]() mutable {
                if (guard) {
                    callback(task.get());
                }
            }, [](diagnostics::Failure) {
            });
        });
    }
    /**
     * @brief 通知身份的 GUI 合并交付；任意线程只登记身份，同一订阅最多排队一次。
     * @note 在 GUI 线程构造和析构，回调只在 GUI 线程执行；析构使尚未执行的交付失效。
     */
    class NotificationUpdates final {
    public:
        NotificationUpdates(QObject *, std::function<void(const std::vector<std::uint64_t> &)>, std::uint64_t id = 0);
        ~NotificationUpdates();
        NotificationUpdates(const NotificationUpdates &) = delete;
        NotificationUpdates &operator=(const NotificationUpdates &) = delete;

    private:
        struct Delivery;
        std::shared_ptr<Delivery> delivery;
        delegates::Connection connection;
    };
    /// @brief 通知中心的 Qt 列表投影；身份、终态和按钮能力均来自独立通知快照。
    class NotificationListModel final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
        Q_PROPERTY(int running READ running NOTIFY activityChanged)
        Q_PROPERTY(int waiting READ waiting NOTIFY activityChanged)
        Q_PROPERTY(int paused READ paused NOTIFY activityChanged)
        Q_PROPERTY(bool canPause READ can_pause NOTIFY activityChanged)
        Q_PROPERTY(bool canResume READ can_resume NOTIFY activityChanged)
        Q_PROPERTY(bool canCancel READ can_cancel NOTIFY activityChanged)
        Q_PROPERTY(QVariant activityDetail READ activity_detail NOTIFY activityChanged)
    public:
        enum Role {
            Title = Qt::UserRole + 1,
            Detail,
            State,
            Active,
            CancelRequested,
            Progress,
            HasProgress,
            Wires,
            Cancellable,
            StateCode,
            Id,
            Pausable,
            Paused,
            PauseRequested,
            Elapsed,
            Completed,
            Total,
            Unit,
            StageId,
            StageLabel,
            Steps,
            WaitReason,
            Timing,
            StageNumber,
            StageCount
        };
        explicit NotificationListModel(QObject *parent = nullptr);
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : int(rows.size());
        }
        int running() const {
            return running_count;
        }
        int waiting() const {
            return waiting_count;
        }
        int paused() const {
            return paused_count;
        }
        bool can_pause() const {
            return pausable_count > 0;
        }
        bool can_resume() const {
            return resumable_count > 0;
        }
        bool can_cancel() const {
            return cancellable_count > 0;
        }
        UiText activity_detail() const {
            return activity;
        }
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        Q_INVOKABLE void cancel(QString id);
        Q_INVOKABLE void pause(QString id);
        Q_INVOKABLE void resume(QString id);
        Q_INVOKABLE void cancelActive();
        Q_INVOKABLE void pauseActive();
        Q_INVOKABLE void resumeActive();
        Q_INVOKABLE void clearFinished();
        Q_INVOKABLE void dismiss(QString id);
    signals:
        void countChanged();
        void activityChanged();

    private:
        struct Row {
            std::shared_ptr<application::Notification> observation;
            application::NotificationSnapshot snapshot;
            std::vector<application::Transfer> transfers;
            std::chrono::steady_clock::time_point observed = std::chrono::steady_clock::now();
        };
        void apply_changes(const std::vector<std::uint64_t> &);
        void update_activity();
        std::vector<Row> rows;
        std::unique_ptr<NotificationUpdates> updates;
        /// @brief 纯显示时钟只外推缓存时间和速率，不读取通知中心或 Jobs。
        QTimer display_clock;
        int running_count = 0, waiting_count = 0, paused_count = 0, pausable_count = 0, resumable_count = 0,
            cancellable_count = 0;
        UiText activity;
    };
    /** @brief GUI 异步边界的调度事实订阅；通知已独立存在，不由任务结算自动决定业务终态。 */
    void observe_job(const std::shared_ptr<application::Notification> &, jobs::TaskView);
    /// @brief 将普通业务回调映射后的进度直接交给通知；没有通知时无操作。
    void report_notification(const std::shared_ptr<application::Notification> &, application::NotificationProgress);
    void bind_notification_cancel(const std::shared_ptr<application::Notification> &, std::function<void()>);
    void complete_notification(const std::shared_ptr<application::Notification> &,
        const jobs::Outcome &,
        UiText detail = {},
        std::source_location = std::source_location::current());

}
