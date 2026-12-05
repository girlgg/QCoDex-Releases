#pragma once
#include "localization/message.hpp"
#include <qcodex/application/export.hpp>
#include "parameters.hpp"
#include "catalog/asset_model.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/catalog/service.hpp>
#include "parameters/preferences.hpp"
#include <QTimer>
#include <QUrl>

namespace qcodex::desktop {
    class ExportController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool opened READ opened NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool configuring READ configuring_options NOTIFY changed)
        Q_PROPERTY(bool canStart READ can_start NOTIFY changed)
        Q_PROPERTY(QVariant scope READ scope NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant validation READ validation NOTIFY changed)
        Q_PROPERTY(QString directory READ directory NOTIFY settingsChanged)
        Q_PROPERTY(QUrl directoryUrl READ directory_url NOTIFY settingsChanged)
        Q_PROPERTY(QString fileName READ file_name NOTIFY settingsChanged)
        Q_PROPERTY(QVariant outputPreview READ output_preview NOTIFY changed)
        Q_PROPERTY(bool individualDirectories READ individual_directories NOTIFY settingsChanged)
        Q_PROPERTY(int existing READ existing NOTIFY settingsChanged)
        Q_PROPERTY(bool stopOnFailure READ stop_on_failure NOTIFY settingsChanged)
        Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged)
        Q_PROPERTY(int activeGroup READ active_group NOTIFY groupsChanged)
        Q_PROPERTY(QObject *parameters READ parameters CONSTANT)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
        Q_PROPERTY(QVariant report READ report NOTIFY changed)
        Q_PROPERTY(QUrl reportUrl READ report_url NOTIFY changed)
        Q_PROPERTY(QVariant saveError READ save_error NOTIFY saveChanged)
        Q_PROPERTY(bool savePending READ save_pending NOTIFY saveChanged)
        Q_PROPERTY(bool pickerBusy READ picker_busy NOTIFY pickerChanged)
        Q_PROPERTY(bool pickerOpened READ picker_opened NOTIFY pickerChanged)
        Q_PROPERTY(QAbstractItemModel *pickerAssets READ picker_assets CONSTANT)
        Q_PROPERTY(bool pickerHasMore READ picker_has_more NOTIFY pickerChanged)
        Q_PROPERTY(QVariant pickerStatus READ picker_status NOTIFY pickerChanged)
    public:
        ExportController(
            const exporting::Service &, const catalog::Service &, jobs::Executor &, QObject *parent = nullptr);
        ~ExportController() override;
        void set_installation(std::optional<source::SourceContext>);
        void set_highest_texture_quality(bool);
        void open(source::SourceContext, exporting::Scope, UiText label);
        void open_selected(source::SourceContext,
            exporting::Scope,
            UiText label,
            QUrl directory,
            QString exporter_id,
            QString existing);
        void suspend();
        void resume();
        bool configuring_options() const {
            return configuring;
        }
        void configure_group(const exporting::ExporterInfo &,
            const asset::AssetRef &,
            exporting::Options,
            jobs::TaskView,
            exporting::Interaction::Decision);
        bool opened() const {
            return is_open;
        }
        bool busy() const {
            return is_busy;
        }
        bool can_start() const;
        UiText scope() const {
            return scope_text;
        }
        UiText status() const {
            return status_text;
        }
        UiText validation() const;
        QString file_name() const {
            return filename;
        }
        bool individual_directories() const {
            return use_individual_directories;
        }
        UiText output_preview() const;
        QString directory() const {
            return output_directory;
        }
        int existing() const {
            return static_cast<int>(settings.existing);
        }
        bool stop_on_failure() const {
            return settings.stop_on_failure;
        }

        QUrl directory_url() const {
            return QUrl::fromLocalFile(output_directory);
        }
        QVariantList groups() const;
        int active_group() const {
            return active;
        }
        QObject *parameters() {
            return &parameter_rows;
        }
        double progress() const {
            return current_progress;
        }
        UiText report() const {
            return report_text;
        }
        QUrl report_url() const {
            return published_report_url;
        }
        UiText save_error() const {
            return save_error_text;
        }
        bool save_pending() const {
            return revision != written;
        }
        bool picker_busy() const {
            return picker_loading;
        }
        bool picker_opened() const {
            return is_picker_open;
        }
        QAbstractItemModel *picker_assets() {
            return &picker_asset_rows;
        }
        bool picker_has_more() const {
            return picker_cursor.has_value();
        }
        UiText picker_status() const {
            return picker_status_text;
        }
        Q_INVOKABLE void selectGroup(int);
        Q_INVOKABLE void selectFactory(int group, int factory);
        Q_INVOKABLE void restoreDefaults();
        Q_INVOKABLE void setFileName(const QString &);
        Q_INVOKABLE void setIndividualDirectories(bool);
        Q_INVOKABLE void setDirectory(const QString &);
        Q_INVOKABLE void chooseDirectory(const QUrl &);
        Q_INVOKABLE void setExisting(int);
        Q_INVOKABLE void setStopOnFailure(bool);
        Q_INVOKABLE void openPicker(const QString &);
        Q_INVOKABLE void searchPicker(const QString &, bool next = false);
        Q_INVOKABLE void pickAsset(int);
        Q_INVOKABLE void closePicker();
        Q_INVOKABLE void cancelPickerQuery();
        Q_INVOKABLE void start();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void close();
        Q_INVOKABLE void retrySave();
        Q_INVOKABLE bool flush();
    signals:
        void changed();
        void groupsChanged();
        void settingsChanged();
        void saveChanged();
        void pickerChanged();

    private:
        struct Shortcut {
            QString exporter_id;
        };
        std::optional<Shortcut> shortcut;
        struct Work;
        struct Result;
        std::shared_ptr<exporting::Interaction> interaction;
        std::map<std::string, exporting::Interaction::Decision> option_decisions;
        bool configuring = false;
        std::string interaction_key(const exporting::ExporterInfo &, const asset::AssetRef &) const;
        void cancel_options();

        bool has_export_request() const;
        void submit(std::unique_ptr<Work>);
        void poll();
        void clear_pending();
        void finish_result();
        bool load_factory(ExportGroupState &, std::string, diagnostics::Failure &operation_failure);
        void remember();
        void start_save();
        void settle_save(bool reschedule = true);
        std::string choice_key(const ExportGroupState &) const;
        std::string profile_key(const ExportGroupState &) const;
        const exporting::Service &exports;
        const catalog::Service &catalog;
        jobs::Executor &executor;

        ExportParameters parameter_rows;
        AssetModel picker_asset_rows;
        QTimer timer, save_delay;
        std::optional<source::SourceContext> installation;
        std::optional<exporting::Request> request;
        std::optional<exporting::Inspection> inspection;
        std::vector<ExportGroupState> export_groups;
        int active = 0;
        exporting::TaskSettings settings;
        QString filename = "{name}";
        bool use_individual_directories = false;
        QString output_directory, picker_field;
        UiText report_text;
        UiText scope_text;
        UiText status_text, save_error_text, picker_status_text;
        std::vector<std::string> picker_types;
        std::optional<std::string> picker_cursor;
        QUrl published_report_url;
        double current_progress = -1;
        bool is_open = false, is_busy = false, closing = false, is_picker_open = false, saving = false;
        std::uint64_t epoch = 0, revision = 0, written = 0, inflight = 0;
        parameters::ExportOptions preferences;
        jobs::TaskView task;
        std::shared_ptr<application::Notification> execution_notice;
        std::unique_ptr<NotificationUpdates> execution_updates;
        jobs::Subscription operation_terminal;
        bool operation_ready = false;
        jobs::TaskHandle save_task;
        jobs::Task<catalog::CatalogPage> picker_task;
        bool picker_loading = false, picker_append = false;
        void settle_picker();
        jobs::Task<Result> query_task;
        jobs::Task<application::ExportResult> export_task;
        std::unique_ptr<Work> pending, active_work;
        std::unique_ptr<Result> result;
    };
} // namespace qcodex::desktop
