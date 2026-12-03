#include "transfer_tasks.hpp"
#include <qcodex/diagnostics/log.hpp>
#include "localization/message.hpp"
#include <QPointer>
#include <QCoreApplication>
#include <set>
#include <QVariantMap>
#include <algorithm>
namespace qcodex::desktop {

    namespace {
        UiText text(const localization::Text &value) {
            return ui_text(value);
        }
        QString text(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString text(const char *value) {
            return QString::fromUtf8(value);
        }
        QString text(const std::string &value) {
            return QString::fromUtf8(value.data(), qsizetype(value.size()));
        }
        QString bytes(double value) {
            for (const auto *unit : {"B", "KiB", "MiB", "GiB"}) {
                if (value < 1024 || std::string_view(unit) == "GiB") {
                    return QString::number(value, 'f', std::string_view(unit) == "B" ? 0 : 2) + " " + unit;
                }
                value /= 1024;
            }
            return {};
        }
        QString code(const application::NotificationSnapshot &value) {
            if (value.active()) {
                if (value.cancel_requested) {
                    return "cancelling";
                }
                if (value.activity.paused) {
                    return "paused";
                }
                if (value.activity.pause_requested) {
                    return "pausing";
                }
                return value.activity.waiting ? "queued" : "running";
            }
            switch (value.state) {
            case application::NotificationState::succeeded:
                return "succeeded";
            case application::NotificationState::failed:
                return "failed";
            case application::NotificationState::cancelled:
                return "cancelled";
            case application::NotificationState::information:
                return "information";
            case application::NotificationState::warning:
                return "warning";
            case application::NotificationState::active:
                break;
            }
            return {};
        }
        UiText unit_label(std::string_view id) {
            if (id == "parts") {
                return ui_message("ui.Loading.parts");
            }
            if (id == "bytes") {
                return text("B");
            }
            if (id == "samples") {
                return ui_message("ui.render.samples");
            }
            if (id == "frames") {
                return ui_message("ui.render.frames_unit");
            }
            if (id == "assets") {
                return ui_message("ui.TaskList.assets");
            }
            if (id == "files") {
                return ui_message("ui.TaskList.files");
            }
            if (id == "rows") {
                return ui_message("ui.TaskList.rows");
            }
            if (id == "items") {
                return ui_message("ui.TaskList.items");
            }
            if (id == "surfaces") {
                return ui_message("ui.Loading.unit_surfaces");
            }
            if (id == "models") {
                return ui_message("ui.Loading.unit_models");
            }
            if (id == "placements") {
                return ui_message("ui.Loading.unit_placements");
            }
            if (id == "candidates") {
                return ui_message("ui.Loading.unit_candidates");
            }
            if (id == "materials") {
                return ui_message("ui.Loading.unit_materials");
            }
            if (id == "images") {
                return ui_message("ui.Loading.unit_images");
            }
            return text(id);
        }
        UiText stage_label(std::string_view id) {
            if (id == "read.cache") {
                return ui_message("ui.Loading.read_cache");
            }
            if (id == "read.download") {
                return ui_message("ui.Loading.read_download");
            }
            if (id == "read.images") {
                return ui_message("ui.Loading.images");
            }
            if (id == "render.prepare") {
                return ui_message("ui.render.prepare_stage");
            }
            if (id == "render.samples" || id == "render.frame") {
                return ui_message("ui.render.render_stage");
            }
            if (id == "render.encode") {
                return ui_message("ui.render.encode_stage");
            }
            if (id == "render.published") {
                return ui_message("ui.render.publish_stage");
            }
            if (id == "plan") {
                return ui_message("message.controller.freeze_plan");
            }
            if (id == "read") {
                return ui_message("message.controller.read_source");
            }
            if (id == "encode") {
                return ui_message("message.controller.encode");
            }
            if (id == "publish") {
                return ui_message("message.controller.publish");
            }
            if (id == "complete") {
                return ui_message("message.controller.finish");
            }
            if (id == "index") {
                return ui_message("message.catalog-controller.reading_existing_asset_catalog");
            }
            return {};
        }
        UiText status(const application::NotificationSnapshot &value) {
            auto id = code(value);
            if (id == "information") {
                return ui_message("ui.Notifications.information");
            }
            if (id == "warning") {
                return ui_message("ui.Notifications.warning");
            }
            if (id == "paused") {
                return ui_message("ui.TaskList.paused");
            }
            if (id == "pausing") {
                return ui_message("ui.TaskList.pausing");
            }
            if (id == "cancelling") {
                return ui_message("message.transfer-tasks.cancelling");
            }
            if (id == "queued") {
                if (value.activity.wait_reason == "dependency") {
                    return ui_message("ui.TaskList.dependency");
                }
                if (value.activity.wait_reason == "quota") {
                    return ui_message("ui.TaskList.quota");
                }
                return ui_message("message.transfer-tasks.waiting");
            }
            if (id == "running") {
                return ui_message("message.transfer-tasks.processing");
            }
            if (id == "succeeded") {
                return ui_message("ui.TransferTasksPane.completed");
            }
            if (id == "failed") {
                return ui_message("ui.TransferTasksPane.failed");
            }
            return ui_message("message.transfer-tasks.cancelled");
        }
    }
    std::shared_ptr<application::Notification> create_preview_notification(localization::Text title) {
        auto notice = application::Notification::CreateProgress(std::move(title));
        notice->SetDocument("preview/desktop", 0);
        return notice;
    }
    QVariantMap notification_progress(const std::shared_ptr<application::Notification> &observation) {
        if (!observation) {
            return {};
        }
        const auto value = observation->Snapshot();
        const auto &progress = value.progress;
        QVariantList steps;
        for (const auto &step : value.activity.steps) {
            steps.push_back(QVariantMap{{"id", QString::fromStdString(step.id)},
                {"name", text(step.name)},
                {"unit", QString::fromStdString(step.progress.unit)},
                {"unitLabel", unit_label(step.progress.unit)},
                {"completed", qulonglong(step.progress.completed)},
                {"total", step.progress.total ? QVariant::fromValue(qulonglong(*step.progress.total)) : QVariant{}}});
        }
        return {{"title", QVariant::fromValue(value.title)},
            {"status", status(value)},
            {"steps", steps},
            {"id", QString::number(value.id)},
            {"active", value.active()},
            {"cancelled", value.state == application::NotificationState::cancelled},
            {"cancelRequested", value.cancel_requested},
            {"cancellable", value.active() && value.cancellable},
            {"state", int(value.state)},
            {"elapsedMs", value.elapsed_ms},
            {"stage", QString::fromStdString(progress.stage_id)},
            {"stageLabel", stage_label(progress.stage_id)},
            {"detail", QVariant::fromValue(progress.detail.empty() ? value.title : progress.detail)},
            {"completed", qulonglong(progress.completed)},
            {"total", progress.total ? QVariant::fromValue(qulonglong(*progress.total)) : QVariant{}},
            {"unit", QString::fromStdString(progress.unit)},
            {"unitLabel", unit_label(progress.unit)},
            {"failure", value.failure ? QVariant::fromValue(value.failure->message) : QVariant{}}};
    }

    jobs::Dispatch gui_dispatcher(QObject *target) {
        const QPointer<QObject> weak(target);
        return [weak](std::function<void()> callback, std::function<void(diagnostics::Failure)> reject) {
            auto *application = QCoreApplication::instance();
            if (!application) {
                reject(diagnostics::Failure{"dispatcher_closed", "GUI dispatcher is closed"});
                return;
            }
            auto rejected = std::make_shared<std::function<void(diagnostics::Failure)>>(std::move(reject));
            if (!QMetaObject::invokeMethod(application, [weak, callback = std::move(callback), rejected] {
                if (weak) {
                    callback();
                } else {
                    (*rejected)(diagnostics::Failure{"observer_closed", "Observer is closed"});
                }
            }, Qt::QueuedConnection)) {
                (*rejected)(diagnostics::Failure{"dispatcher_closed", "GUI dispatcher rejected work"});
            }
        };
    }
    void observe_stream(const std::shared_ptr<application::Notification> &observation,
        std::size_t image,
        localization::Text name,
        const asset::StreamProgress &progress) {
        if (progress.phase == asset::StreamPhase::download) {
            observation->Stream(image, name, progress.current, progress.completed, progress.total);
        } else {
            observation->ResourceFinished(image);
        }
    }
    asset::StreamProgressSink stream_observer(
        std::shared_ptr<application::Notification> observation, std::size_t image, std::string name) {
        return [observation = std::move(observation), image, name = std::move(name)](
                   const asset::StreamProgress &progress) {
            observe_stream(observation, image, name, progress);
        };
    }
    struct NotificationUpdates::Delivery {
        std::mutex mutex;
        std::set<std::uint64_t> ids;
        bool queued = false, closed = false;
        QPointer<QObject> target;
        std::function<void(const std::vector<std::uint64_t> &)> apply;
    };
    NotificationUpdates::NotificationUpdates(
        QObject *target, std::function<void(const std::vector<std::uint64_t> &)> apply, std::uint64_t filter)
        : delivery(std::make_shared<Delivery>()) {
        delivery->target = target;
        delivery->apply = std::move(apply);
        connection =
            application::NotificationCenter::OnChanged().Subscribe([state = delivery, filter](std::uint64_t id) {
            if (filter && id != filter) {
                return;
            }
            {
                const std::lock_guard lock(state->mutex);
                if (state->closed) {
                    return;
                }
                state->ids.insert(id);
                if (state->queued) {
                    return;
                }
                state->queued = true;
            }
            auto *application = QCoreApplication::instance();
            if (!application || !QMetaObject::invokeMethod(application, [state] {
                std::vector<std::uint64_t> ids;
                {
                    const std::lock_guard lock(state->mutex);
                    state->queued = false;
                    if (state->closed) {
                        return;
                    }
                    ids.assign(state->ids.begin(), state->ids.end());
                    state->ids.clear();
                }
                // 目标和回调仅在 GUI 线程读取；析构同样在 GUI 线程执行。
                if (state->target) {
                    state->apply(ids);
                }
            }, Qt::QueuedConnection)) {
                const std::lock_guard lock(state->mutex);
                state->queued = false;
            }
        });
    }
    NotificationUpdates::~NotificationUpdates() {
        {
            const std::lock_guard lock(delivery->mutex);
            delivery->closed = true;
        }
        connection.Disconnect();
    }
    NotificationListModel::NotificationListModel(QObject *parent) : QAbstractListModel(parent) {
        updates = std::make_unique<NotificationUpdates>(this, [this](const auto &ids) {
            apply_changes(ids);
        });
        // 先订阅，再取初始列表；并发创建、修改和移除均会在排队交付中重新查证。
        for (const auto &notice : application::NotificationCenter::Entries()) {
            const auto snapshot = notice->Snapshot();
            if (!snapshot.document_id.starts_with("preview/")) {
                rows.push_back({notice, snapshot, notice->Transfers()});
            }
        }
        display_clock.setInterval(1000);
        connect(&display_clock, &QTimer::timeout, this, [this] {
            for (std::size_t n = 0; n < rows.size(); ++n) {
                if (rows[n].snapshot.active()) {
                    emit dataChanged(index(int(n)), index(int(n)), {Elapsed, Timing, Wires});
                }
            }
        });
        update_activity();
    }
    QHash<int, QByteArray> NotificationListModel::roleNames() const {
        return {{Title, "taskTitle"},
            {Detail, "taskDetail"},
            {State, "taskState"},
            {Active, "taskActive"},
            {CancelRequested, "taskCancelRequested"},
            {Progress, "taskProgress"},
            {HasProgress, "noticeHasProgress"},
            {Wires, "taskWires"},
            {Cancellable, "taskCancellable"},
            {StateCode, "taskStateCode"},
            {Id, "taskId"},
            {Pausable, "taskPausable"},
            {Paused, "taskPaused"},
            {PauseRequested, "taskPauseRequested"},
            {Elapsed, "taskElapsed"},
            {Completed, "taskCompleted"},
            {Total, "taskTotal"},
            {Unit, "taskUnit"},
            {StageId, "taskStageId"},
            {StageLabel, "taskStage"},
            {Steps, "taskSteps"},
            {WaitReason, "taskWaitReason"},
            {Timing, "taskTiming"},
            {StageNumber, "taskStageNumber"},
            {StageCount, "taskStageCount"}};
    }
    QVariant NotificationListModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount()) {
            return {};
        }
        const auto &row = rows[std::size_t(index.row())];
        const auto &item = row.snapshot;
        const auto &p = item.progress;
        const auto elapsed = item.active()
            ? std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - row.observed).count()
            : 0.;
        switch (role) {
        case Id:
            return QString::number(item.id);
        case StateCode:
            return code(item);
        case Title:
            return text(item.title);
        case Detail:
            return text(p.detail.empty() && item.failure ? item.failure->message : p.detail);
        case State:
            return status(item);
        case Active:
            return item.active();
        case CancelRequested:
            return item.cancel_requested;
        case Progress:
            return p.total ? (*p.total ? double(p.completed) / double(*p.total) : 1.) : -1.;
        case HasProgress:
            return item.progress_notification;
        case Cancellable:
            return item.active() && item.cancellable;
        case Pausable:
            return item.pausable && item.active() && !item.cancel_requested;
        case Paused:
            return item.activity.paused;
        case PauseRequested:
            return item.activity.pause_requested;
        case Elapsed:
            return (item.elapsed_ms + elapsed) / 1000.;
        case Completed:
            return qulonglong(p.completed);
        case Total:
            return p.total ? QVariant::fromValue(qulonglong(*p.total)) : QVariant{};
        case Unit:
            return unit_label(p.unit);
        case StageId:
            return text(p.stage_id);
        case StageLabel:
            return stage_label(p.stage_id);
        case WaitReason:
            return text(item.activity.wait_reason);
        case StageNumber:
            return p.stage;
        case StageCount:
            return p.stages;
        case Timing:
            return QVariantMap{
                {"queueMs",
                    item.activity.queued_ms +
                        (item.activity.timing_active && item.activity.wait_reason == "queue" ? elapsed : 0.)},
                {"dependencyMs",
                    item.activity.dependency_ms +
                        (item.activity.timing_active && item.activity.wait_reason == "dependency" ? elapsed : 0.)},
                {"quotaMs",
                    item.activity.quota_ms +
                        (item.activity.timing_active && item.activity.wait_reason == "quota" ? elapsed : 0.)},
                {"activeMs",
                    item.activity.active_ms +
                        (item.activity.timing_active && !item.activity.paused && !item.activity.waiting ? elapsed
                                                                                                        : 0.)},
                {"pausedMs",
                    item.activity.paused_ms + (item.activity.timing_active && item.activity.paused ? elapsed : 0.)}};
        case Steps: {
            QVariantList result;
            for (const auto &step : item.activity.steps) {
                result.push_back(QVariantMap{{"id", text(step.id)},
                    {"name", stage_label(step.id).isEmpty() ? text(step.name) : stage_label(step.id)},
                    {"detail", text(step.progress.detail)},
                    {"completed", qulonglong(step.progress.completed)},
                    {"unit", unit_label(step.progress.unit)}});
            }
            return result;
        }
        case Wires: {
            QVariantList result;
            for (const auto &wire : row.transfers) {
                result.push_back(QVariantMap{{"name", text(wire.name)},
                    {"key", text(wire.key)},
                    {"progress",
                        wire.total && *wire.total ? std::clamp(double(wire.received) / double(*wire.total), 0., 1.)
                                                  : -1.},
                    {"detail",
                        bytes(double(wire.received)) + " / " +
                            (wire.total ? bytes(double(*wire.total)) : QString("?")) + " · " +
                            bytes(elapsed < 1000. ? wire.rate : 0.) + "/s"}});
            }
            return result;
        }
        default:
            return {};
        }
    }
    void report_notification(
        const std::shared_ptr<application::Notification> &notice, application::NotificationProgress progress) {
        if (notice) {
            notice->UpdateProgress(std::move(progress));
        }
    }
    void observe_job(const std::shared_ptr<application::Notification> &notice, jobs::TaskView task) {
        if (!notice || !task.valid() || !notice->Snapshot().active()) {
            return;
        }
        struct Refresh {
            std::mutex mutex;
            bool updating = false, pending = false;
        };
        const auto serial = std::make_shared<Refresh>();
        const auto refresh = [weak = std::weak_ptr(notice), control = task.weak_control(), serial] {
            {
                const std::lock_guard lock(serial->mutex);
                serial->pending = true;
                if (serial->updating) {
                    return;
                }
                serial->updating = true;
            }
            for (;;) {
                {
                    const std::lock_guard lock(serial->mutex);
                    if (!serial->pending) {
                        serial->updating = false;
                        return;
                    }
                    serial->pending = false;
                }
                // 单个发布者读取最新事实；任何广播和外部委托均不持有交付锁。
                const auto notice = weak.lock();
                const auto state = control.lock();
                if (!notice || !state || !notice->Snapshot().active()) {
                    continue;
                }
                const jobs::TaskView task(state);
                const auto snapshot = task.snapshot();
                if (snapshot.cancel_requested) {
                    notice->SetCancellationRequested();
                }
                if (snapshot.pausable) {
                    notice->SetPauseActions([task] {
                        task.pause();
                    }, [task] {
                        task.resume();
                    });
                } else {
                    notice->SetPauseActions({}, {});
                }
                application::NotificationActivity activity;
                activity.timing_active = snapshot.active();
                activity.waiting = snapshot.state == jobs::State::queued || snapshot.waiting != jobs::WaitReason::none;
                activity.paused = snapshot.paused;
                activity.pause_requested = snapshot.pause_requested;
                activity.queued_ms = snapshot.queued_ms;
                activity.dependency_ms = snapshot.dependency_ms;
                activity.quota_ms = snapshot.quota_ms;
                activity.active_ms = snapshot.active_ms;
                activity.paused_ms = snapshot.paused_ms;
                switch (snapshot.waiting) {
                case jobs::WaitReason::none:
                    break;
                case jobs::WaitReason::dependency:
                    activity.wait_reason = "dependency";
                    break;
                case jobs::WaitReason::queue:
                    activity.wait_reason = "queue";
                    break;
                case jobs::WaitReason::quota:
                    activity.wait_reason = "quota";
                    break;
                case jobs::WaitReason::paused:
                    activity.wait_reason = "paused";
                    break;
                }
                notice->SetActivity(std::move(activity));
            }
        };
        notice->SetActivitySubscription(task.OnActivityChanged().Subscribe(refresh));
        if (!notice->Snapshot().cancellable) {
            notice->SetCancelAction([task] {
                task.cancel();
            });
        }
        refresh();
    }
    void bind_notification_cancel(
        const std::shared_ptr<application::Notification> &notice, std::function<void()> callback) {
        notice->SetCancelAction(std::move(callback));
    }
    void complete_notification(const std::shared_ptr<application::Notification> &notice,
        const jobs::Outcome &outcome,
        UiText detail,
        std::source_location location) {
        if (outcome.failure && outcome.failure->kind != diagnostics::FailureKind::cancelled) {
            diagnostics::log_at(diagnostics::Severity::error, location, "Desktop", *outcome.failure);
            if (notice) {
                notice->Fail(*outcome.failure, detail.value(), location);
            }
            return;
        }
        if (outcome.state == jobs::State::failed &&
            (!outcome.failure || outcome.failure->kind != diagnostics::FailureKind::cancelled)) {
            diagnostics::Failure failure{"operation_failed", detail.value()};
            diagnostics::log_at(diagnostics::Severity::error, location, "Desktop", failure);
            if (notice) {
                notice->Fail(std::move(failure), detail.value(), location);
            }
            return;
        }
        if (!notice) {
            return;
        }
        if (outcome.state == jobs::State::cancelled ||
            (outcome.failure && outcome.failure->kind == diagnostics::FailureKind::cancelled)) {
            notice->Cancelled(detail.value());
        } else {
            notice->Complete(detail.value());
        }
    }
    void NotificationListModel::cancel(QString id) {
        for (const auto &row : rows) {
            if (QString::number(row.snapshot.id) == id) {
                row.observation->RequestCancel();
                break;
            }
        }
    }
    void NotificationListModel::pause(QString id) {
        for (const auto &row : rows) {
            if (QString::number(row.snapshot.id) == id) {
                row.observation->RequestPause();
                break;
            }
        }
    }
    void NotificationListModel::resume(QString id) {
        for (const auto &row : rows) {
            if (QString::number(row.snapshot.id) == id) {
                row.observation->RequestResume();
                break;
            }
        }
    }
    void NotificationListModel::cancelActive() {
        const auto current = rows;
        for (const auto &row : current) {
            row.observation->RequestCancel();
        }
    }
    void NotificationListModel::pauseActive() {
        const auto current = rows;
        for (const auto &row : current) {
            row.observation->RequestPause();
        }
    }
    void NotificationListModel::resumeActive() {
        const auto current = rows;
        for (const auto &row : current) {
            row.observation->RequestResume();
        }
    }
    void NotificationListModel::dismiss(QString id) {
        bool ok = false;
        const auto value = id.toULongLong(&ok);
        if (ok) {
            application::NotificationCenter::Dismiss(value);
        }
    }
    void NotificationListModel::clearFinished() {
        application::NotificationCenter::ClearFinished();
    }
    void NotificationListModel::apply_changes(const std::vector<std::uint64_t> &ids) {
        bool count_changed = false;
        for (const auto id : ids) {
            const auto notice = application::NotificationCenter::Find(id);
            const auto at = std::ranges::find(rows, id, [](const auto &row) {
                return row.snapshot.id;
            });
            if (!notice || notice->Snapshot().document_id.starts_with("preview/")) {
                if (at != rows.end()) {
                    const auto n = int(at - rows.begin());
                    beginRemoveRows({}, n, n);
                    rows.erase(at);
                    endRemoveRows();
                    count_changed = true;
                }
                continue;
            }
            auto snapshot = notice->Snapshot();
            if (at == rows.end()) {
                const auto position = std::ranges::find_if(rows, [id](const auto &row) {
                    return row.snapshot.id < id;
                });
                const auto n = int(position - rows.begin());
                beginInsertRows({}, n, n);
                rows.insert(position, Row{notice, std::move(snapshot), notice->Transfers()});
                endInsertRows();
                count_changed = true;
            } else if (snapshot.revision > at->snapshot.revision) {
                const auto n = int(at - rows.begin());
                at->snapshot = std::move(snapshot);
                at->transfers = notice->Transfers();
                at->observed = std::chrono::steady_clock::now();
                emit dataChanged(index(n), index(n));
            }
        }
        if (count_changed) {
            emit countChanged();
        }
        update_activity();
    }
    void NotificationListModel::update_activity() {
        int running = 0, waiting = 0, paused = 0, pausable = 0, resumable = 0, cancellable = 0;
        UiText detail;
        for (std::size_t n = 0; n < rows.size(); ++n) {
            const auto &row = rows[n];
            const auto &item = row.snapshot;
            if (item.active()) {
                pausable +=
                    item.pausable && !item.activity.pause_requested && !item.activity.paused && !item.cancel_requested;
                resumable += item.resumable && item.activity.paused && !item.cancel_requested;
                cancellable += item.cancellable && !item.cancel_requested;
                if (item.activity.paused) {
                    ++paused;
                } else if (item.activity.waiting) {
                    ++waiting;
                } else {
                    ++running;
                }
                if (detail.isEmpty()) {
                    detail = text(item.title) + " · " + text(item.progress.detail);
                }
            }
        }
        if (running + waiting + paused) {
            if (!display_clock.isActive()) {
                display_clock.start();
            }
        } else {
            display_clock.stop();
        }
        if (running_count != running || waiting_count != waiting || paused_count != paused ||
            pausable_count != pausable || resumable_count != resumable || cancellable_count != cancellable ||
            activity != detail) {
            running_count = running;
            waiting_count = waiting;
            paused_count = paused;
            pausable_count = pausable;
            resumable_count = resumable;
            cancellable_count = cancellable;
            activity = detail;
            emit activityChanged();
        }
    }
}
