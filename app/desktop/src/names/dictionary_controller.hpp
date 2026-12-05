#pragma once
#include "localization/message.hpp"
#include <qcodex/names/service.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QAbstractListModel>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

namespace qcodex::desktop {
    class NotificationUpdates;

    class DictionaryController final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(QVariantList sources READ sources NOTIFY dataChanged)
        Q_PROPERTY(QString activeId READ active_id NOTIFY dataChanged)
        Q_PROPERTY(QVariant summary READ summary NOTIFY dataChanged)
        Q_PROPERTY(QAbstractItemModel *rows READ rows CONSTANT)
        Q_PROPERTY(QString selectedHash READ selected_hash NOTIFY changed)
        Q_PROPERTY(QString selectedName READ selected_name NOTIFY dataChanged)
        Q_PROPERTY(bool manual READ manual NOTIFY dataChanged)
        Q_PROPERTY(QStringList candidates READ candidates NOTIFY dataChanged)
        Q_PROPERTY(bool hasNext READ has_next NOTIFY dataChanged)
        Q_PROPERTY(bool hasPrevious READ has_previous NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
        Q_PROPERTY(bool acquired READ acquired NOTIFY dataChanged)
        Q_PROPERTY(int pageNumber READ page_number NOTIFY changed)
        Q_PROPERTY(bool candidateBusy READ candidate_busy NOTIFY changed)
        Q_PROPERTY(QVariant candidateError READ candidate_error NOTIFY changed)
        Q_PROPERTY(bool missingExportAvailable READ missing_export_available NOTIFY changed)
        Q_PROPERTY(QString missingGame READ missing_game NOTIFY changed)
        Q_PROPERTY(QUrl missingExportDefault READ missing_export_default CONSTANT)
        Q_PROPERTY(QVariant message READ message NOTIFY changed)
        Q_PROPERTY(QString errorCode READ error_code NOTIFY changed)
    public:
        DictionaryController(
            const names::DictionaryService &, const catalog::Service &, jobs::Executor &, QObject *parent = nullptr);
        ~DictionaryController() override;
        QVariantList sources() const {
            return dictionary_sources;
        }
        QString active_id() const {
            return active;
        }
        UiText summary() const {
            return summary_text;
        }
        QAbstractItemModel *rows() {
            return this;
        }
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(row_data.size());
        }
        QVariant data(const QModelIndex &, int role = Qt::DisplayRole) const override;
        QHash<int, QByteArray> roleNames() const override;
        QString selected_hash() const;
        QString selected_name() const {
            return selected_name_text;
        }
        bool manual() const {
            return is_manual;
        }
        QStringList candidates() const {
            return candidate_rows;
        }
        bool has_next() const {
            return paging_ready && next.has_value();
        }
        bool has_previous() const {
            return paging_ready && !history.empty();
        }
        bool busy() const {
            return is_busy || pending;
        }
        bool loaded() const {
            return is_loaded;
        }
        bool acquired() const {
            return is_acquired;
        }
        int page_number() const {
            return static_cast<int>(history.size()) + 1;
        }
        bool candidate_busy() const {
            return is_loading_candidates;
        }
        UiText candidate_error() const {
            return candidate_error_text;
        }
        UiText message() const {
            return message_text;
        }
        QString error_code() const {
            return error;
        }
        void set_installation(std::optional<source::SourceContext>, QString name);
        bool missing_export_available() const {
            return installation.has_value() && !busy() && !closing;
        }
        QString missing_game() const {
            return installation_name;
        }
        QUrl missing_export_default() const;
        Q_INVOKABLE void exportMissing(const QUrl &);
        Q_INVOKABLE void reload();
        Q_INVOKABLE void search(const QString &, const QString &filter);
        Q_INVOKABLE void nextPage();
        Q_INVOKABLE void previousPage();
        Q_INVOKABLE void inspect(const QString &hash);
        Q_INVOKABLE void cancelCandidates();
        Q_INVOKABLE void selectSource(const QString &);
        Q_INVOKABLE void addSource(const QString &, const QString &);
        Q_INVOKABLE void synchronize();
        Q_INVOKABLE void importCsv(const QUrl &, const QString &commit);
        Q_INVOKABLE void importSaluki(const QUrl &);
        Q_INVOKABLE void choose(const QString &);
        Q_INVOKABLE void restoreDefault();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void prepareClose();
        Q_INVOKABLE void resume();
    signals:
        void changed();
        void dataChanged();
        void dictionaryChanged();
        void notice(QVariant message);

    private:
        enum class Operation {
            load,
            select,
            add,
            sync,
            import_csv,
            import_saluki,
            choose,
            restore,
            export_missing
        };
        struct State;
        enum {
            RowDataRole = Qt::UserRole + 1
        };
        void request_reload(bool immediate = false);
        void clear_candidates();
        void run(Operation, std::string first = {}, std::string second = {}, std::filesystem::path path = {});
        void publish(const names::Browse &);
        void publish_status(const names::Status &);
        void publish_choice(const names::ChoiceUpdate &, names::Key, std::string_view, bool manual);
        const names::DictionaryService &service;
        const catalog::Service &catalog;
        std::optional<source::SourceContext> installation;
        QString installation_name;
        jobs::Executor &executor;

        std::vector<jobs::TaskHandle> jobs;
        jobs::TaskHandle current, candidate_task;
        QTimer debounce;
        std::unique_ptr<NotificationUpdates> progress_updates;
        names::Query query;
        std::optional<names::Key> selected;
        std::optional<std::string> next;
        std::vector<std::optional<std::string>> history;
        QVariantList dictionary_sources;
        std::vector<names::Row> row_data;
        QString active;
        QString selected_name_text;
        UiText candidate_error_text;
        UiText summary_text;
        QString error;
        UiText message_text;
        QStringList candidate_rows;
        std::uint64_t epoch = 0;
        std::uint64_t candidate_epoch = 0;
        names::Identity identity;
        bool is_loaded = false, is_acquired = false, is_loading_candidates = false;
        QTimer names_debounce;
        delegates::Connection dictionary_connection;
        bool is_busy = false, mutation = false, pending = false, closing = false, is_manual = false,
             paging_ready = true;
    };
}
