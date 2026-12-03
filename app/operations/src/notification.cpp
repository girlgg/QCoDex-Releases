#include <qcodex/diagnostics/log.hpp>
#include <qcodex/application/notification.hpp>
#include <algorithm>
#include <atomic>

namespace qcodex::application {
    namespace {
        struct Center {
            std::mutex mutex;
            bool enabled = false;
            std::atomic<std::uint64_t> next_id = 0;
            delegates::Event<void(std::uint64_t)> changed;
            std::vector<std::shared_ptr<Notification>> entries;
        };
        Center center;
        using Clock = std::chrono::steady_clock;
        void accrue_activity(NotificationActivity &activity, Clock::duration elapsed) {
            if (!activity.timing_active) {
                return;
            }
            const auto ms = std::chrono::duration<double, std::milli>(elapsed).count();
            if (activity.paused) {
                activity.paused_ms += ms;
            } else if (activity.wait_reason == "dependency") {
                activity.dependency_ms += ms;
            } else if (activity.wait_reason == "quota") {
                activity.quota_ms += ms;
            } else if (activity.waiting) {
                activity.queued_ms += ms;
            } else {
                activity.active_ms += ms;
            }
        }
    }
    Notification::Notification(std::uint64_t id, localization::Text title) {
        value.id = id;
        value.title = std::move(title);
    }
    void Notification::Changed() {
        ++value.revision;
    }
    void Notification::Publish(bool prune) {
        std::vector<std::shared_ptr<Notification>> removed;
        {
            const std::lock_guard lock(center.mutex);
            if (std::ranges::find(center.entries, this, [](const auto &entry) {
                return entry.get();
            }) == center.entries.end()) {
                return;
            }
            if (prune) {
                std::size_t finished = 0;
                std::erase_if(center.entries, [&](const auto &notice) {
                    if (!notice->Snapshot().active() && ++finished > 100) {
                        removed.push_back(notice);
                        return true;
                    }
                    return false;
                });
            }
        }
        center.changed.Broadcast(value.id);
        for (const auto &notice : removed) {
            center.changed.Broadcast(notice->value.id);
        }
    }
    void NotificationCenter::Initialize() {
        const std::lock_guard lock(center.mutex);
        center.enabled = true;
    }
    void NotificationCenter::Shutdown() {
        std::vector<std::shared_ptr<Notification>> removed;
        {
            const std::lock_guard lock(center.mutex);
            center.enabled = false;
            removed.swap(center.entries);
        }
        for (const auto &notice : removed) {
            center.changed.Broadcast(notice->value.id);
        }
    }
    delegates::SubscriptionView<void(std::uint64_t)> NotificationCenter::OnChanged() {
        return center.changed.Subscriptions();
    }
    std::shared_ptr<Notification> NotificationCenter::Find(std::uint64_t id) {
        const std::lock_guard lock(center.mutex);
        const auto at = std::ranges::find(center.entries, id, [](const auto &notice) {
            return notice->value.id;
        });
        return at == center.entries.end() ? nullptr : *at;
    }
    std::shared_ptr<Notification> NotificationCenter::Create(localization::Text title, bool progress) {
        const auto notice = std::shared_ptr<Notification>(new Notification(++center.next_id, std::move(title)));
        notice->value.progress_notification = progress;
        {
            const std::lock_guard lock(center.mutex);
            if (!center.enabled) {
                return notice;
            }
            center.entries.insert(center.entries.begin(), notice);
        }
        center.changed.Broadcast(notice->value.id);
        return notice;
    }
    std::vector<std::shared_ptr<Notification>> NotificationCenter::Entries() {
        const std::lock_guard lock(center.mutex);
        return center.entries;
    }
    void NotificationCenter::Dismiss(std::uint64_t id) {
        std::shared_ptr<Notification> removed;
        {
            const std::lock_guard lock(center.mutex);
            const auto at = std::ranges::find(center.entries, id, [](const auto &notice) {
                return notice->value.id;
            });
            if (at == center.entries.end()) {
                return;
            }
            removed = std::move(*at);
            center.entries.erase(at);
        }
        center.changed.Broadcast(id);
    }
    void NotificationCenter::ClearFinished() {
        std::vector<std::shared_ptr<Notification>> removed;
        {
            const std::lock_guard lock(center.mutex);
            std::erase_if(center.entries, [&](const auto &notice) {
                if (!notice->Snapshot().active()) {
                    removed.push_back(notice);
                    return true;
                }
                return false;
            });
        }
        for (const auto &notice : removed) {
            center.changed.Broadcast(notice->value.id);
        }
    }
    std::shared_ptr<Notification> Notification::CreateProgress(localization::Text title) {
        return NotificationCenter::Create(std::move(title));
    }
    void Notification::Info(localization::Text message) {
        auto notice = NotificationCenter::Create(std::move(message), false);
        notice->Finish(NotificationState::information, {}, {});
    }
    void Notification::Warning(localization::Text message, std::source_location location) {
        diagnostics::log_at(diagnostics::Severity::warning,
            location,
            "Application",
            diagnostics::Failure{"application_warning", message});
        auto notice = NotificationCenter::Create(std::move(message), false);
        notice->Finish(NotificationState::warning, {}, {});
    }
    void Notification::Error(diagnostics::Failure failure, std::source_location location) {
        auto notice = NotificationCenter::Create(failure.message, false);
        notice->Fail(std::move(failure), {}, location);
    }
    void Notification::Error(localization::Text message, std::source_location location) {
        diagnostics::log_at(
            diagnostics::Severity::error, location, "Application", diagnostics::Failure{"operation_failed", message});
        auto notice = NotificationCenter::Create(std::move(message), false);
        notice->Finish(NotificationState::failed, {}, {});
    }
    NotificationSnapshot Notification::Snapshot() const {
        const std::lock_guard lock(mutex);
        auto snapshot = value;
        accrue_activity(snapshot.activity, Clock::now() - activity_updated);
        if (snapshot.active()) {
            snapshot.elapsed_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
        }
        return snapshot;
    }
    void Notification::SetDetail(localization::Text detail) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            value.progress.detail = std::move(detail);
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::SetProgress(std::uint64_t completed, std::optional<std::uint64_t> total) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            value.progress.completed = completed;
            value.progress.total = total;
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::SetStage(
        localization::Text detail, std::optional<std::pair<std::uint64_t, std::uint64_t>> counts) {
        NotificationProgress progress{"operation", std::move(detail), "items"};
        if (counts) {
            progress.completed = counts->first;
            progress.total = counts->second;
        }
        UpdateProgress(std::move(progress));
    }
    void Notification::UpdateProgress(NotificationProgress progress) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            value.progress = std::move(progress);
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::SetActivity(NotificationActivity activity) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            activity.steps = std::move(value.activity.steps);
            value.activity = std::move(activity);
            activity_updated = Clock::now();
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::UpdateStep(NotificationStep step) {
        {
            const std::lock_guard lock(mutex);
            if (!value.active()) {
                return;
            }
            const auto at = std::ranges::find(value.activity.steps, step.id, &NotificationStep::id);
            if (at != value.activity.steps.end()) {
                *at = std::move(step);
            } else if (value.activity.steps.size() < 100) {
                value.activity.steps.push_back(std::move(step));
            } else {
                return;
            }
            Changed();
        }
        Publish();
    }
    void Notification::SetCancelAction(delegates::Delegate<void()> action) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            cancel_action = std::move(action);
            value.cancellable = cancel_action.IsBound();
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::SetPauseActions(delegates::Delegate<void()> pause, delegates::Delegate<void()> resume) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            pause_action = std::move(pause);
            resume_action = std::move(resume);
            value.pausable = pause_action.IsBound();
            value.resumable = resume_action.IsBound();
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::SetActivitySubscription(delegates::Connection connection) {
        delegates::Connection previous;
        {
            const std::lock_guard lock(mutex);
            if (!value.active()) {
                return;
            }
            previous = std::move(activity_subscription);
            activity_subscription = std::move(connection);
        }
    }
    void Notification::RequestCancel() {
        delegates::Delegate<void()> action;
        {
            const std::lock_guard lock(mutex);
            if (!value.active() || value.cancel_requested || !cancel_action.IsBound()) {
                return;
            }
            value.cancel_requested = true;
            action = cancel_action;
            Changed();
        }
        Publish();
        action.ExecuteIfBound();
    }
    void Notification::RequestPause() {
        delegates::Delegate<void()> action;
        {
            const std::lock_guard lock(mutex);
            if (!value.active() || value.cancel_requested || value.activity.pause_requested || value.activity.paused) {
                return;
            }
            action = pause_action;
            value.activity.pause_requested = action.IsBound();
            Changed();
        }
        Publish();
        action.ExecuteIfBound();
    }
    void Notification::SetCancellationRequested() {
        std::unique_lock lock(mutex);
        if (value.active() && !value.cancel_requested) {
            value.cancel_requested = true;
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::RequestResume() {
        delegates::Delegate<void()> action;
        {
            const std::lock_guard lock(mutex);
            if (!value.active() || value.cancel_requested || !value.activity.paused) {
                return;
            }
            action = resume_action;
        }
        Publish();
        action.ExecuteIfBound();
    }
    void Notification::Finish(
        NotificationState state, std::optional<diagnostics::Failure> failure, localization::Text detail) {
        delegates::Delegate<void()> cancel, pause, resume;
        delegates::Connection subscription;
        {
            const std::lock_guard lock(mutex);
            if (!value.active()) {
                return;
            }
            accrue_activity(value.activity, Clock::now() - activity_updated);
            value.activity.timing_active = false;
            value.state = state;
            value.failure = std::move(failure);
            if (value.failure && !value.failure->message.empty()) {
                if (detail.empty()) {
                    detail = value.failure->message;
                } else if (detail != value.failure->message) {
                    detail += " · " + value.failure->message;
                }
            }
            if (!detail.empty()) {
                value.progress.detail = std::move(detail);
            }
            value.elapsed_ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
            value.cancellable = value.pausable = value.resumable = false;
            value.activity.paused = value.activity.pause_requested = value.activity.waiting = false;
            subscription = std::move(activity_subscription);
            cancel = std::move(cancel_action);
            pause = std::move(pause_action);
            resume = std::move(resume_action);
            Changed();
        }
        Publish(true);
    }
    void Notification::Complete(localization::Text detail) {
        Finish(NotificationState::succeeded, {}, std::move(detail));
    }
    void Notification::Fail(diagnostics::Failure failure, localization::Text detail, std::source_location location) {
        diagnostics::log_at(diagnostics::Severity::error, location, "Application", failure);
        Finish(NotificationState::failed, std::move(failure), std::move(detail));
    }
    void Notification::Cancelled(localization::Text detail) {
        Finish(NotificationState::cancelled, {}, std::move(detail));
    }
    void Notification::SetDocument(std::string id, std::uint64_t generation) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            value.document_id = std::move(id);
            value.document_generation = generation;
            Changed();
            lock.unlock();
            Publish();
        }
    }
    void Notification::Stream(std::size_t resource,
        localization::Text name,
        std::string key,
        std::uint64_t received,
        std::optional<std::uint64_t> total) {
        std::unique_lock lock(mutex);
        if (!value.active()) {
            return;
        }
        const auto now = Clock::now();
        auto &entry = streams[resource];
        if (entry.wire.key != key || received < entry.wire.received) {
            entry.samples.clear();
        }
        entry.wire = {std::move(name), std::move(key), received, total, 0};
        entry.samples.emplace_back(now, received);
        while (entry.samples.size() > 2 && now - entry.samples[1].first >= std::chrono::seconds(1)) {
            entry.samples.pop_front();
        }
        Changed();
        lock.unlock();
        Publish();
    }
    void Notification::ResourceFinished(std::size_t resource) {
        std::unique_lock lock(mutex);
        if (value.active()) {
            streams.erase(resource);
            Changed();
            lock.unlock();
            Publish();
        }
    }
    std::vector<Transfer> Notification::Transfers() const {
        const std::lock_guard lock(mutex);
        std::vector<Transfer> result;
        const auto now = Clock::now();
        for (const auto &[id, entry] : streams) {
            auto wire = entry.wire;
            if (value.active() && entry.samples.size() > 1 &&
                now - entry.samples.back().first < std::chrono::seconds(1)) {
                const auto seconds = std::chrono::duration<double>(now - entry.samples.front().first).count();
                if (seconds > 0) {
                    wire.rate = double(wire.received - entry.samples.front().second) / seconds;
                }
            }
            result.push_back(std::move(wire));
        }
        return result;
    }
}
