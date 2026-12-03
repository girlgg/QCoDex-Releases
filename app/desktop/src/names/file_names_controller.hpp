#pragma once
#include "localization/message.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QVariantMap>

namespace qcodex::desktop {
    class NotificationUpdates;

    class FileNamesController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool pending READ pending NOTIFY changed)
        Q_PROPERTY(bool paused READ paused NOTIFY changed)
        Q_PROPERTY(bool failed READ failed NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant importSummary READ import_summary NOTIFY changed)
        Q_PROPERTY(QVariant auditError READ audit_error NOTIFY changed)
        Q_PROPERTY(QVariantMap lastRun READ last_run NOTIFY changed)
    public:
        FileNamesController(
            const catalog::Service &, names::ImportStatusReader, jobs::Executor &, QObject *parent = nullptr);
        ~FileNamesController() override;
        bool available() const {
            return is_available;
        }
        bool busy() const {
            return is_busy;
        }
        bool pending() const {
            return pending_count;
        }
        bool paused() const {
            return is_busy ? task_paused : is_paused;
        }
        bool failed() const {
            return failed_count;
        }
        UiText status() const {
            return status_text;
        }
        UiText import_summary() const {
            return import_summary_text;
        }
        UiText audit_error() const {
            return audit_error_text;
        }
        QVariantMap last_run() const {
            return last_run_time;
        }
        void set_installation(std::optional<source::SourceContext>);
        void catalog_busy(bool);
        void sources_ready(std::span<const catalog::CatalogSource>, bool automatic = true);
        void pause_updates() {
            pause();
        }
        void sources_indexed(std::span<const catalog::CatalogSource>, const asset::NameIndexReport &);
        void request(bool retry_failed = false);
        void prepare_close();
        void resume();
        Q_INVOKABLE void toggle();
        Q_INVOKABLE void retry() {
            request(true);
        }
    signals:
        void changed();
        void namesChanged();

    private:
        void queue(bool retry_failed);
        void start();
        void pause();
        void clear_pending();
        void read_audit();
        void reap();
        const catalog::Service &service;
        names::ImportStatusReader audit_reader;
        jobs::Executor &jobs;

        std::optional<source::SourceContext> installation;
        std::vector<std::pair<std::string, std::uint64_t>> inputs;
        std::vector<jobs::TaskHandle> handles;
        jobs::TaskHandle current, audit_task;
        std::unique_ptr<NotificationUpdates> progress_updates;
        std::uint64_t epoch = 0, active_epoch = 0, audit_epoch = 0;
        bool task_paused = false;
        bool is_available = false, ready = false, inputs_known = false, blocked = false, is_busy = false,
             pending_count = false, retry_count = false, is_paused = false, failed_count = false, closing = false,
             resume_paused = false;
        UiText import_summary_text, audit_error_text;
        UiText status_text;
        QVariantMap last_run_time;
        jobs::TaskScope name_tasks;
    };
}
