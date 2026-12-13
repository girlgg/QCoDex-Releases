#include <qcodex/application/notification.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <algorithm>
#include <mutex>

namespace qcodex::application {
    /** @brief 独立保护单条通知的数据与委托，委托只在释放锁后执行。 */
    struct NotificationRecord {
        std::mutex mutex;
        NotificationSnapshot value;
        NotificationActions actions;

        NotificationSnapshot snapshot() {
            const std::lock_guard lock(mutex);
            return value;
        }

        bool active() {
            const std::lock_guard lock(mutex);
            return value.active();
        }
    };

    namespace {
        struct Center {
            std::mutex mutex;
            bool enabled = false;
            std::uint64_t next_id = 0;
            delegates::Event<void(std::uint64_t)> changed;
            std::vector<std::shared_ptr<NotificationRecord>> entries;
        };
        Center center;

        auto find_entry(std::uint64_t id) {
            return std::ranges::find(center.entries, id, [](const auto &entry) {
                return entry->value.id;
            });
        }

        std::shared_ptr<NotificationRecord> find(std::uint64_t id) {
            const std::lock_guard lock(center.mutex);
            const auto at = find_entry(id);
            return at == center.entries.end() ? nullptr : *at;
        }

        void set_actions(NotificationRecord &record, NotificationActions actions) {
            record.value.cancellable = actions.cancel.IsBound();
            record.value.pausable = actions.pause.IsBound();
            record.value.resumable = actions.resume.IsBound();
            record.actions = std::move(actions);
        }

        void prune_history() {
            std::vector<std::shared_ptr<NotificationRecord>> removed;
            {
                const std::lock_guard lock(center.mutex);
                std::size_t finished = 0;
                std::erase_if(center.entries, [&](const auto &entry) {
                    if (!entry->active() && ++finished > 100) {
                        removed.push_back(entry);
                        return true;
                    }
                    return false;
                });
            }
            for (const auto &entry : removed) {
                center.changed.Broadcast(entry->value.id);
            }
        }

        std::shared_ptr<NotificationRecord> publish(NotificationSnapshot value, NotificationActions actions = {}) {
            auto record = std::make_shared<NotificationRecord>();
            record->value = std::move(value);
            set_actions(*record, std::move(actions));
            {
                const std::lock_guard lock(center.mutex);
                record->value.id = ++center.next_id;
                if (!center.enabled) {
                    return record;
                }
                center.entries.insert(center.entries.begin(), record);
            }
            if (!record->active()) {
                prune_history();
            }
            center.changed.Broadcast(record->value.id);
            return record;
        }
    }

    NotificationTask::NotificationTask(std::shared_ptr<NotificationRecord> value) : record(std::move(value)) {}

    NotificationTask::operator bool() const {
        return static_cast<bool>(record);
    }

    std::uint64_t NotificationTask::id() const {
        return record ? record->value.id : 0;
    }

    bool NotificationTask::cancellation_requested() const {
        if (!record) {
            return false;
        }
        const std::lock_guard lock(record->mutex);
        return record->value.cancel_requested;
    }

    void NotificationTask::update(NotificationUpdate change) const {
        if (!record) {
            return;
        }
        NotificationActions previous_actions;
        {
            const std::lock_guard lock(record->mutex);
            auto &value = record->value;
            if (!value.active()) {
                return;
            }
            auto progress = change.progress ? std::move(*change.progress) : value.progress;
            if (progress.estimated_percent) {
                progress.estimated_percent =
                    std::clamp(*progress.estimated_percent, value.progress.estimated_percent.value_or(0), 99u);
            }
            if (change.detail) {
                progress.detail = std::move(*change.detail);
            }
            if (change.count) {
                progress.completed = change.count->first;
                progress.total = change.count->second;
            }
            const auto activity = change.activity.value_or(value.activity);
            const bool cancelling = value.cancel_requested || change.cancelling;
            if (progress == value.progress && activity == value.activity && cancelling == value.cancel_requested &&
                !change.actions) {
                return;
            }
            value.progress = std::move(progress);
            value.activity = activity;
            value.cancel_requested = cancelling;
            if (change.actions) {
                previous_actions = std::move(record->actions);
                set_actions(*record, std::move(*change.actions));
            }
        }
        center.changed.Broadcast(id());
    }

    void NotificationTask::finish(NotificationOutcome outcome, std::source_location location) const {
        if (!record) {
            return;
        }
        NotificationActions retired_actions;
        std::optional<diagnostics::Failure> failure;
        {
            const std::lock_guard lock(record->mutex);
            auto &value = record->value;
            if (!value.active()) {
                return;
            }
            value.state = outcome.cancelled ? NotificationState::cancelled
                : outcome.failure           ? NotificationState::failed
                                            : NotificationState::succeeded;
            if (value.state == NotificationState::succeeded && value.progress.estimated_percent) {
                value.progress.estimated_percent = 100;
            }
            failure = outcome.failure;
            value.failure = std::move(outcome.failure);
            if (!outcome.detail.empty()) {
                value.progress.detail = std::move(outcome.detail);
            }
            value.activity = {};
            retired_actions = std::move(record->actions);
            set_actions(*record, {});
        }
        if (failure) {
            diagnostics::log_at(diagnostics::Severity::error, location, "Application", *failure);
        }
        prune_history();
        center.changed.Broadcast(id());
    }

    void NotificationCenter::Initialize() {
        const std::lock_guard lock(center.mutex);
        center.enabled = true;
    }

    void NotificationCenter::Shutdown() {
        std::vector<std::shared_ptr<NotificationRecord>> removed;
        {
            const std::lock_guard lock(center.mutex);
            center.enabled = false;
            removed.swap(center.entries);
        }
        for (const auto &entry : removed) {
            center.changed.Broadcast(entry->value.id);
        }
    }

    void NotificationCenter::post(NotificationLevel level, localization::Text message, std::source_location location) {
        auto state = NotificationState::information;
        if (level == NotificationLevel::warning) {
            state = NotificationState::warning;
            diagnostics::log_at(diagnostics::Severity::warning,
                location,
                "Application",
                diagnostics::Failure{"application_warning", message});
        } else if (level == NotificationLevel::error) {
            state = NotificationState::failed;
            diagnostics::log_at(diagnostics::Severity::error,
                location,
                "Application",
                diagnostics::Failure{"operation_failed", message});
        }
        publish({.title = std::move(message), .state = state});
    }

    NotificationTask NotificationCenter::begin(localization::Text title, NotificationActions actions) {
        return NotificationTask(publish({.title = std::move(title)}, std::move(actions)));
    }

    delegates::SubscriptionView<void(std::uint64_t)> NotificationCenter::OnChanged() {
        return center.changed.Subscriptions();
    }

    std::optional<NotificationSnapshot> NotificationCenter::snapshot(std::uint64_t id) {
        if (const auto entry = find(id)) {
            return entry->snapshot();
        }
        return {};
    }

    std::vector<NotificationSnapshot> NotificationCenter::snapshots() {
        std::vector<std::shared_ptr<NotificationRecord>> entries;
        {
            const std::lock_guard lock(center.mutex);
            entries = center.entries;
        }
        std::vector<NotificationSnapshot> result;
        result.reserve(entries.size());
        for (const auto &entry : entries) {
            result.push_back(entry->snapshot());
        }
        return result;
    }

    void NotificationCenter::request(std::uint64_t id, NotificationAction request) {
        const auto entry = find(id);
        if (!entry) {
            return;
        }
        delegates::Delegate<void()> action;
        {
            const std::lock_guard lock(entry->mutex);
            auto &value = entry->value;
            if (!value.active() || value.cancel_requested) {
                return;
            }
            switch (request) {
            case NotificationAction::cancel:
                action = entry->actions.cancel;
                value.cancel_requested = action.IsBound();
                break;
            case NotificationAction::pause:
                if (!value.activity.paused && !value.activity.pause_requested) {
                    action = entry->actions.pause;
                    value.activity.pause_requested = action.IsBound();
                }
                break;
            case NotificationAction::resume:
                if (value.activity.paused) {
                    action = entry->actions.resume;
                }
                break;
            }
        }
        if (action.IsBound()) {
            center.changed.Broadcast(id);
            action.ExecuteIfBound();
        }
    }

    void NotificationCenter::dismiss(std::uint64_t id) {
        std::shared_ptr<NotificationRecord> removed;
        {
            const std::lock_guard lock(center.mutex);
            const auto at = find_entry(id);
            if (at == center.entries.end()) {
                return;
            }
            removed = std::move(*at);
            center.entries.erase(at);
        }
        center.changed.Broadcast(id);
    }

    void NotificationCenter::clear_finished() {
        std::vector<std::shared_ptr<NotificationRecord>> removed;
        {
            const std::lock_guard lock(center.mutex);
            std::erase_if(center.entries, [&](const auto &entry) {
                if (!entry->active()) {
                    removed.push_back(entry);
                    return true;
                }
                return false;
            });
        }
        for (const auto &entry : removed) {
            center.changed.Broadcast(entry->value.id);
        }
    }
}
