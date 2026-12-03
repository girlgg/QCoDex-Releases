#pragma once
#include "localization/message.hpp"

#include <qcodex/sources/resource_service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <memory>
#include <vector>

namespace qcodex::desktop {
    class NotificationUpdates;
    class ProbeController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool cancelRequested READ cancel_requested NOTIFY changed)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant message READ message NOTIFY changed)
        Q_PROPERTY(QString errorCode READ error_code NOTIFY changed)
        Q_PROPERTY(QVariantMap installation READ installation NOTIFY changed)
    public:
        ProbeController(const sources::ResourceService &games, jobs::Executor &jobs, QObject *parent = nullptr);
        ~ProbeController() override;
        bool busy() const {
            return is_busy;
        }
        bool cancel_requested() const {
            return cancellation_requested;
        }
        double progress() const {
            return current_progress;
        }
        UiText status() const {
            return status_text;
        }
        UiText message() const {
            return message_text;
        }
        QString error_code() const {
            return failure_code;
        }
        QVariantMap installation() const {
            return current_installation;
        }
        const std::optional<source::SourceContext> &identified_installation() const {
            return is_identified;
        }
        Q_INVOKABLE void start(const QUrl &location);
        Q_INVOKABLE void cancel();
    signals:
        void changed();
        void identified();

    private:
        void finish(
            std::uint64_t generation, tasks::Result<source::SourceContext> result, const jobs::Outcome &outcome);
        const sources::ResourceService &games;
        jobs::Executor &jobs;

        std::vector<jobs::TaskHandle> tasks;
        jobs::TaskHandle current;
        std::unique_ptr<NotificationUpdates> progress_updates;
        std::uint64_t generation = 0;
        bool is_busy = false;
        bool cancellation_requested = false;
        double current_progress = -1;
        QString status_text = QStringLiteral("idle");
        UiText message_text;
        QString failure_code;
        QVariantMap current_installation;
        std::optional<source::SourceContext> is_identified;
    };
}
