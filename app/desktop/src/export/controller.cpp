#include <qcodex/application/export.hpp>
#include "tasks/outcome.hpp"
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/asset/display_name.hpp>
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "controller.hpp"
#include "parameters/profile_exchange.hpp"
#include "format_pages.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/export/naming.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <fstream>
#include <utility>
#include <QPointer>

namespace qcodex::desktop::export_reports {
    /// @brief 桌面摘要只读取报告中实际显示的字段，其他导出记录字段由 Glaze 验证并跳过。
    struct Item {
        std::string status, name;
        std::vector<std::string> diagnostics;
    };
}
namespace qcodex::desktop {
    namespace {
        using Json = exporting::SettingsValue;
        UiText failure(const std::optional<diagnostics::Failure> &failure) {
            return task_error(
                failure, qcodex::desktop::ui_message("message.controller.export_task_returned_no_result"));
        }
        UiText stage(std::string_view value) {
            if (value == "plan") {
                return qcodex::desktop::ui_message("message.controller.freeze_plan");
            }
            if (value == "read") {
                return qcodex::desktop::ui_message("message.controller.read_source");
            }
            if (value == "encode") {
                return qcodex::desktop::ui_message("message.controller.encode");
            }
            if (value == "publish") {
                return qcodex::desktop::ui_message("message.controller.publish");
            }
            if (value == "complete") {
                return qcodex::desktop::ui_message("message.controller.finish");
            }
            return QString::fromUtf8(value.data(), qsizetype(value.size()));
        }
        UiText report_summary(const exporting::Report &report) {
            auto result = ui_message("message.controller.succeeded_failed_skipped_unsupported_cancelled_report",
                {report.succeeded,
                    report.failed,
                    report.skipped,
                    report.unsupported,
                    report.cancelled_items,
                    QString::fromStdWString(report.report_path.native())});
            if (report.failed || report.unsupported) {
                std::ifstream file(report.report_path);
                if (!file.is_open()) {
                    return result + "\nCould not read export report";
                }
                std::string line;
                unsigned shown = 0;
                while (shown < 10 && std::getline(file, line)) {
                    export_reports::Item row;
                    if (const auto error = glz::read<serialization::JsonReadOptions{}>(row, line); error) {
                        result += "\n" + QString::fromStdString(glz::format_error(error, line));
                        break;
                    }
                    if (row.status != "failed" && row.status != "unsupported") {
                        continue;
                    }
                    result += "\n" + QString::fromStdString(row.name) + "：";
                    for (const auto &diagnostic : row.diagnostics) {
                        result += QString::fromStdString(diagnostic) + "；";
                    }
                    ++shown;
                }
                if (file.bad()) {
                    result += "\nCould not read export report";
                }
            }
            return result;
        }
    } // namespace
    class DesktopExportInteraction final : public exporting::Interaction {
    public:
        explicit DesktopExportInteraction(ExportController *owner) : owner(owner) {}
        void configure(const exporting::ExporterInfo &info,
            const asset::AssetRef &sample,
            exporting::Options options,
            jobs::TaskView task,
            Decision decision) override {
            if (!owner || task.ready() || task.snapshot().cancel_requested) {
                decision(diagnostics::cancellation_failure());
                return;
            }
            owner->configure_group(info, sample, std::move(options), task, std::move(decision));
        }

    private:
        QPointer<ExportController> owner;
    };
    std::string ExportController::interaction_key(
        const exporting::ExporterInfo &info, const asset::AssetRef &sample) const {
        for (const auto &group : export_groups) {
            if (group.selection.exporter_id == info.id && group.info.sample.identity == sample.identity &&
                std::ranges::find(group.info.binding.type_ids, sample.type_id) != group.info.binding.type_ids.end()) {
                return group.info.binding.id + "/" + info.id;
            }
        }
        return {};
    }
    void ExportController::configure_group(const exporting::ExporterInfo &info,
        const asset::AssetRef &sample,
        exporting::Options options,
        jobs::TaskView task,
        exporting::Interaction::Decision decision) {
        if (export_page(info.settings.page_id).isEmpty()) {
            decision(diagnostics::Failure{"unsupported_export_interaction", "Exporter options page is not registered"});
            return;
        }
        if (task.ready() || task.snapshot().cancel_requested) {
            decision(diagnostics::cancellation_failure());
            return;
        }
        const auto key = interaction_key(info, sample);
        if (key.empty()) {
            decision(
                diagnostics::Failure{"unsupported_export_interaction", "This export group is no longer available"});
            return;
        }
        if (option_decisions.contains(key)) {
            decision(diagnostics::Failure{
                "export_interaction_busy", "This export group already has an active options page"});
            return;
        }
        exporting::SettingsValue values_value;
        diagnostics::Failure values_failure;
        const bool values = parameter_rows.apply_texture_quality(info, options, values_value, values_failure);
        if (!values) {
            decision(values_failure);
            return;
        }
        for (auto &group : export_groups) {
            if (group.info.binding.id + "/" + group.selection.exporter_id == key) {
                const bool selected = &group == &export_groups[std::size_t(active)];
                if (selected) {
                    parameter_rows.bind(nullptr);
                }
                group.selection.configuration = std::move(options);
                group.values = std::move(values_value);
                group.drafts.clear();
                group.errors.clear();
                if (selected) {
                    parameter_rows.bind(&group);
                }
                break;
            }
        }
        option_decisions.emplace(key, std::move(decision));
        configuring = true;
        is_busy = false;
        is_open = true;
        status_text = ui_message("ui.ExportDialog.export_parameters");
        emit changed();
    }
    void ExportController::cancel_options() {
        configuring = false;
        auto decisions = std::move(option_decisions);
        option_decisions.clear();
        for (auto &[key, decision] : decisions) {
            decision(diagnostics::cancellation_failure());
        }
    }
    struct ExportController::Work {
        enum class Kind {
            inspect,
            run
        };
        Kind kind = Kind::inspect;
        std::uint64_t epoch = 0;
        exporting::Request request;
        UiText title;
    };
    struct ExportController::Result {
        std::optional<exporting::Inspection> inspection;
        std::optional<exporting::Report> report;
        UiText summary;
    };
    bool ExportController::has_export_request() const {
        return (this->active_work && this->active_work->kind == Work::Kind::run) ||
            (this->pending && this->pending->kind == Work::Kind::run);
    }
    ExportController::ExportController(
        const exporting::Service &exports, const catalog::Service &catalog, jobs::Executor &executor, QObject *parent)
        : QObject(parent), exports(exports), catalog(catalog), executor(executor), parameter_rows(exports, this),
          picker_asset_rows(this) {
        this->use_individual_directories = this->preferences.individual_directories;
        this->output_directory = QString::fromStdString(this->preferences.directory);
        this->settings.existing = static_cast<exporting::ExistingFiles>(this->preferences.existing);
        this->settings.stop_on_failure = this->preferences.stop_on_failure;
        interaction = std::make_shared<DesktopExportInteraction>(this);
        this->timer.setInterval(40);
        connect(&this->timer, &QTimer::timeout, this, &ExportController::poll);
        this->save_delay.setSingleShot(true);
        this->save_delay.setInterval(300);
        connect(&this->save_delay, &QTimer::timeout, this, &ExportController::start_save);
        connect(&this->parameter_rows, &ExportParameters::edited, this, &ExportController::remember);
        connect(&this->parameter_rows, &ExportParameters::changed, this, &ExportController::changed);
    }
    ExportController::~ExportController() {
        this->closing = true;
        cancel();
        this->timer.stop();
        operation_terminal.reset();
        this->task.wait();
        operation_ready = bool(active_work);
        poll();
        flush();
        this->parameter_rows.bind(nullptr);
    }
    void ExportController::set_installation(std::optional<source::SourceContext> installation) {
        this->installation = std::move(installation);
        this->closing = false;
        if (has_export_request()) {
            return;
        }
        cancel();
        this->is_open = false;
        this->request.reset();
        this->inspection.reset();
        this->parameter_rows.bind(nullptr);
        this->export_groups.clear();
        emit groupsChanged();
        emit changed();
    }
    void ExportController::set_highest_texture_quality(bool enabled) {
        parameter_rows.set_highest_texture_quality(enabled);
        if (export_groups.empty()) {
            return;
        }
        parameter_rows.bind(nullptr);
        for (auto &group : export_groups) {
            auto configuration = group.selection.configuration;
            exporting::SettingsValue values;
            diagnostics::Failure failure;
            if (parameter_rows.apply_texture_quality(group.exporter(), configuration, values, failure)) {
                group.selection.configuration = std::move(configuration);
                group.values = std::move(values);
            } else {
                status_text = ui_text(failure.message);
            }
        }
        parameter_rows.bind(&export_groups[std::size_t(active)]);
    }
    bool ExportController::can_start() const {
        return !this->closing && !this->is_busy && this->request && this->inspection && this->inspection->total &&
            !this->output_directory.trimmed().isEmpty() && (!configuring || validation().isEmpty());
    }
    UiText ExportController::validation() const {
        UiText result;
        for (const auto &group : this->export_groups) {
            for (const auto &[key, error] : group.errors) {
                result += ui_text(group.info.binding.name) + "：" + error + "\n";
            }
            if (diagnostics::Failure checked_failure; !this->exports.validate_settings(
                    group.selection.exporter_id, group.selection.configuration, group.info.sample, checked_failure)) {
                result += ui_text(group.info.binding.name) + "：" + ui_text(checked_failure.message) + "\n";
            }
        }
        if (this->inspection) {
            std::string name_value;
            if (diagnostics::Failure name_failure; !exporting::output_name(
                    this->filename.toStdString(), "asset", 1, this->inspection->total > 1, name_value, name_failure)) {
                result += ui_text(name_failure.message);
            }
        }
        return result;
    }
    QVariantList ExportController::groups() const {
        QVariantList values;
        for (const auto &group : this->export_groups) {
            UiTextList factories;
            int selected = 0;
            for (std::size_t i = 0; i < group.info.exporters.size(); ++i) {
                factories.push_back((ui_text(group.info.exporters[i].name)));
                if (group.info.exporters[i].id == group.selection.exporter_id) {
                    selected = int(i);
                }
            }
            values.push_back(QVariantMap{{"name", ui_text(group.info.binding.name)},
                {"count", QString::number(group.info.count)},
                {"factories", factories},
                {"selected", selected}});
        }
        return values;
    }
    std::string ExportController::choice_key(const ExportGroupState &group) const {
        const auto &id = group.info.sample.identity;
        return id.provider_id + "/" + id.family_id + "/" + id.format_version + "/" + group.info.binding.id;
    }
    std::string ExportController::profile_key(const ExportGroupState &group) const {
        return group.selection.exporter_id;
    }
    bool ExportController::load_factory(
        ExportGroupState &group, std::string factory, diagnostics::Failure &operation_failure) {
        auto next = group;
        next.selection = {next.info.binding.id, std::move(factory), {}};
        qcodex::exporting::Options defaults;
        if (!this->exports.saved_settings(next.selection.exporter_id, defaults, operation_failure)) {
            return false;
        }
        next.selection.configuration = std::move(defaults);
        next.drafts.clear();
        next.errors.clear();
        const auto found = preferences.configurations.find(profile_key(next));
        if (found != preferences.configurations.end()) {
            exporting::Options saved_value;
            diagnostics::Failure saved_failure_operation;
            const bool saved = [&]() -> bool {
                exporting::SettingsValue values;
                if (!parameters::exchange::encode(found->second, values, saved_failure_operation)) {
                    return false;
                }
                qcodex::exporting::Options validation_value;
                if (!this->exports.parse_settings(next.selection.exporter_id,
                        values,
                        validation_value,
                        saved_failure_operation,
                        found->second.schema_version)) {
                    return false;
                }
                saved_value = std::move(validation_value);
                return true;
            }();
            if (saved) {
                next.selection.configuration = std::move(saved_value);
            } else {
                save_error_text =
                    ui_message("message.controller.a_saved_export_parameter_is_unavailable_its_default_is_in_use");
                emit saveChanged();
            }
        }
        exporting::SettingsValue values;
        if (!parameter_rows.apply_texture_quality(
                next.exporter(), next.selection.configuration, values, operation_failure)) {
            return false;
        }
        next.values = std::move(values);
        group = std::move(next);
        return true;
    }
    void ExportController::open(source::SourceContext installation, exporting::Scope scope, UiText label) {
        if (this->closing || has_export_request()) {
            return;
        }
        shortcut.reset();
        cancel_options();
        remember();
        this->parameter_rows.bind(nullptr);
        this->export_groups.clear();
        this->inspection.reset();
        this->report_text.clear();
        this->published_report_url = {};
        this->scope_text =
            QString::fromStdString(installation.identity.family_id + " / " + installation.identity.format_version) +
            " · " + label;
        this->active = 0;

        this->is_open = true;
        this->is_picker_open = false;
        this->request = exporting::Request{std::move(installation), std::move(scope), {}, this->settings, {}};
        auto work = std::make_unique<Work>();
        work->request = *this->request;
        work->kind = Work::Kind::inspect;
        submit(std::move(work));
        emit groupsChanged();
        emit settingsChanged();
        emit pickerChanged();
    }
    void ExportController::open_selected(source::SourceContext installation,
        exporting::Scope scope,
        UiText label,
        QUrl directory,
        QString exporter_id,
        QString existing) {
        if (closing || has_export_request()) {
            return;
        }
        if (!directory.isLocalFile()) {
            status_text = QStringLiteral("Choose a local output directory");
            emit changed();
            return;
        }
        const QStringList policies{"skip", "error", "overwrite", "rename"};
        const auto policy = policies.indexOf(existing);
        if (policy < 0) {
            status_text = QStringLiteral("Invalid existing file policy");
            emit changed();
            return;
        }
        open(std::move(installation), std::move(scope), std::move(label));
        output_directory = directory.toLocalFile();
        emit settingsChanged();
        // Map protocol names explicitly rather than depending on enum ordinal values.
        settings.existing = existing == "skip" ? exporting::ExistingFiles::skip
            : existing == "error"              ? exporting::ExistingFiles::error
            : existing == "overwrite"          ? exporting::ExistingFiles::overwrite
                                               : exporting::ExistingFiles::rename;
        shortcut = Shortcut{std::move(exporter_id)};
    }
    void ExportController::selectGroup(int group) {
        if (this->is_busy || group < 0 || std::size_t(group) >= this->export_groups.size()) {
            return;
        }
        this->active = group;
        this->parameter_rows.bind(&this->export_groups[std::size_t(this->active)]);
        emit groupsChanged();
        emit changed();
    }
    void ExportController::selectFactory(int group, int factory) {
        if (configuring || this->is_busy || group < 0 || std::size_t(group) >= this->export_groups.size() ||
            factory < 0 || std::size_t(factory) >= this->export_groups[std::size_t(group)].info.exporters.size()) {
            return;
        }
        remember();
        this->parameter_rows.bind(nullptr);
        this->active = group;
        auto &value = this->export_groups[std::size_t(group)];
        if (diagnostics::Failure loaded_failure;
            !load_factory(value, value.info.exporters[std::size_t(factory)].id, loaded_failure)) {
            this->status_text = ui_text(loaded_failure.message);
        }
        this->parameter_rows.bind(&value);
        remember();
        emit groupsChanged();
        emit changed();
    }
    void ExportController::restoreDefaults() {
        if (this->is_busy || this->export_groups.empty()) {
            return;
        }
        auto &group = this->export_groups[std::size_t(this->active)];
        if (diagnostics::Failure restored_failure; ![&]() -> bool {
            qcodex::exporting::Options defaults;
            if (!this->exports.default_settings(group.selection.exporter_id, defaults, restored_failure)) {
                return false;
            }
            exporting::SettingsValue values;
            if (!parameter_rows.apply_texture_quality(group.exporter(), defaults, values, restored_failure)) {
                return false;
            }
            this->parameter_rows.bind(nullptr);
            group.selection.configuration = std::move(defaults);
            group.values = std::move(values);
            group.drafts.clear();
            group.errors.clear();
            this->parameter_rows.bind(&group);
            remember();
            return true;
        }()) {
            this->status_text = ui_text(restored_failure.message);
        }
        emit changed();
    }
    UiText ExportController::output_preview() const {
        if (!this->inspection || this->export_groups.empty()) {
            return {};
        }
        std::filesystem::path output_value;
        diagnostics::Failure output_failure;
        const bool output = [&]() -> bool {
            const auto &group = this->export_groups[std::size_t(this->active)];
            std::string stem;
            if (!exporting::output_name(this->filename.toStdString(),
                    group.info.sample_name,
                    1,
                    this->inspection->total > 1 && group.info.binding.input_contract != "qcodex.animation",
                    stem,
                    output_failure)) {
                return false;
            }
            std::filesystem::path directory;
            if (!io::decode_path(this->output_directory.toStdString(), directory, output_failure)) {
                return false;
            }
            if (this->use_individual_directories) {
                std::filesystem::path folder;
                if (!io::decode_path(stem, folder, output_failure)) {
                    return false;
                }
                directory /= folder;
            }
            std::filesystem::path file;
            if (!io::decode_path(stem + "." + group.exporter().format, file, output_failure)) {
                return false;
            }
            output_value = directory / file;
            return true;
        }();
        return output ? QString::fromStdWString(output_value.native()) : ui_text(output_failure.message);
    }
    void ExportController::setFileName(const QString &value) {
        if (configuring || this->is_busy) {
            return;
        }
        this->filename = value;
        emit settingsChanged();
        emit changed();
    }
    void ExportController::setIndividualDirectories(bool value) {
        if (configuring || this->is_busy) {
            return;
        }
        this->use_individual_directories = value;
        remember();
        emit settingsChanged();
        emit changed();
    }
    void ExportController::setDirectory(const QString &value) {
        if (configuring || this->is_busy) {
            return;
        }
        this->output_directory = value;
        remember();
        emit settingsChanged();
        emit changed();
    }
    void ExportController::chooseDirectory(const QUrl &value) {
        if (value.isLocalFile()) {
            setDirectory(value.toLocalFile());
        }
    }
    void ExportController::setExisting(int value) {
        if (configuring || this->is_busy || value < 0 || value > 3) {
            return;
        }
        this->settings.existing = static_cast<exporting::ExistingFiles>(value);
        remember();
        emit settingsChanged();
    }
    void ExportController::setStopOnFailure(bool value) {
        if (configuring || this->is_busy) {
            return;
        }
        this->settings.stop_on_failure = value;
        remember();
        emit settingsChanged();
    }

    void ExportController::openPicker(const QString &key) {
        if (this->is_busy || !this->request || this->export_groups.empty()) {
            return;
        }
        const auto &group = this->export_groups[std::size_t(this->active)];
        const auto found =
            std::ranges::find(group.exporter().settings.fields, key.toStdString(), &exporting::Field::key);
        if (found == group.exporter().settings.fields.end() || found->type != exporting::FieldType::asset_reference) {
            return;
        }
        this->picker_field = key;
        this->picker_types.clear();
        for (const auto &binding : this->exports.bindings(this->request->installation.identity)) {
            if (std::ranges::any_of(binding.exporters, [&](const auto &id) {
                const auto info = std::ranges::find(this->exports.exporters(), id, &exporting::ExporterInfo::id);
                return info != this->exports.exporters().end() && info->contract == found->asset_contract;
            })) {
                this->picker_types.insert(this->picker_types.end(), binding.type_ids.begin(), binding.type_ids.end());
            }
        }
        std::ranges::sort(this->picker_types);
        this->picker_types.erase(
            std::unique(this->picker_types.begin(), this->picker_types.end()), this->picker_types.end());
        this->is_picker_open = true;
        this->picker_cursor.reset();
        this->picker_asset_rows.replace({});
        this->picker_status_text.clear();
        emit pickerChanged();
        if (this->picker_types.empty()) {
            this->picker_status_text =
                qcodex::desktop::ui_message("message.controller.this_game_has_no_asset_types_eligible_for_binding");
            emit pickerChanged();
        } else {
            searchPicker({});
        }
    }
    void ExportController::searchPicker(const QString &text, bool next) {
        if (is_busy || !is_picker_open || !request || picker_types.empty() || (next && !picker_cursor)) {
            return;
        }
        picker_task.cancel();
        catalog::CatalogQuery query;
        query.text = text.toStdString();
        query.type_ids = picker_types;
        query.limit = 100;
        query.cursor = next ? picker_cursor : std::nullopt;
        picker_append = next;
        picker_task = executor.launch(jobs::Lane::io,
            "background",
            [catalog = &catalog, installation = request->installation, query = std::move(query)](
                jobs::TaskContext &context) -> tasks::Result<catalog::CatalogPage> {
            catalog::CatalogPage catalog_value;
            if (diagnostics::Failure catalog_failure;
                !catalog->query(installation, catalog_value, catalog_failure, query, context.stop_token())) {
                return catalog_failure;
            }
            return catalog_value;
        });
        picker_loading = true;
        timer.start();
        emit pickerChanged();
    }
    void ExportController::settle_picker() {
        if (!picker_loading || !picker_task.ready()) {
            return;
        }
        picker_loading = false;
        auto result = picker_task.get();
        picker_task = {};
        if (result) {
            auto page = std::move(result).value();
            picker_cursor = std::move(page.next_cursor);
            if (picker_append) {
                picker_asset_rows.append(std::move(page.entries));
            } else {
                picker_asset_rows.replace(std::move(page.entries));
            }
            picker_status_text =
                ui_message("message.controller.listed_items_matched", {picker_asset_rows.rowCount(), page.matched});
        } else {
            picker_status_text = ui_text(result.error().message);
        }
        emit pickerChanged();
    }
    void ExportController::cancelPickerQuery() {
        picker_task.cancel();
        picker_task = {};
        picker_loading = false;
        emit pickerChanged();
    }
    void ExportController::pickAsset(int row) {
        if (this->is_busy || !this->is_picker_open) {
            return;
        }
        const auto *entry = this->picker_asset_rows.entry(row);
        if (!entry || !entry->model_available) {
            this->picker_status_text =
                qcodex::desktop::ui_message("message.controller.select_an_asset_with_an_available_model_source");
            emit pickerChanged();
            return;
        }
        this->parameter_rows.set_asset(this->picker_field, entry->ref);
        this->is_picker_open = false;
        emit pickerChanged();
    }
    void ExportController::closePicker() {
        is_picker_open = false;
        cancelPickerQuery();
        emit pickerChanged();
    }
    void ExportController::start() {
        if (!can_start()) {
            return;
        }
        if (configuring) {
            remember();
            configuring = false;
            is_busy = true;
            auto decisions = std::move(option_decisions);
            option_decisions.clear();
            for (const auto &group : export_groups) {
                const auto key = group.info.binding.id + "/" + group.selection.exporter_id;
                if (const auto found = decisions.find(key); found != decisions.end()) {
                    found->second(group.selection.configuration);
                }
            }
            emit changed();
            return;
        }
        remember();
        this->report_text.clear();
        this->published_report_url = {};
        auto work = std::make_unique<Work>();
        work->kind = Work::Kind::run;
        work->request = *this->request;
        work->request.output = this->output_directory.toStdWString();
        work->request.settings = this->settings;
        work->request.filename = this->filename.toStdString();
        work->request.individual_directories = this->use_individual_directories;
        for (const auto &group : this->export_groups) {
            work->request.selections.push_back(group.selection);
        }
        submit(std::move(work));
    }
    void ExportController::clear_pending() {
        this->pending.reset();
    }
    void ExportController::cancel() {
        shortcut.reset();
        cancelPickerQuery();
        cancel_options();
        ++this->epoch;
        clear_pending();
        this->task.cancel();
        if (!this->active_work || this->active_work->kind != Work::Kind::run) {
            this->is_busy = false;
        }
        this->status_text = qcodex::desktop::ui_message("message.controller.cancelling_published_files_are_preserved");
        emit changed();
    }
    void ExportController::close() {
        if (configuring) {
            cancel();
        }
        this->is_open = false;
        this->is_picker_open = false;
        remember();
        if (!has_export_request() && (this->active_work || this->pending)) {
            cancel();
        }
        emit pickerChanged();
        emit changed();
    }
    void ExportController::suspend() {
        this->closing = true;
        this->is_open = false;
        this->is_picker_open = false;
        cancel();
        emit pickerChanged();
    }
    void ExportController::resume() {
        this->closing = false;
        emit changed();
    }
    void ExportController::submit(std::unique_ptr<Work> work) {
        ++this->epoch;
        clear_pending();
        this->task.cancel();
        work->epoch = this->epoch;
        work->title = work->kind == Work::Kind::run
            ? qcodex::desktop::ui_message("ui.ExportDialog.export_assets")
            : qcodex::desktop::ui_message("message.controller.inspect_export_scope");
        this->pending = std::move(work);
        this->is_busy = true;
        this->current_progress = -1;
        this->status_text = qcodex::desktop::ui_message("message.controller.preparing_export_request");
        this->timer.start();
        emit changed();
        poll();
    }
    void ExportController::finish_result() {
        auto result = std::exchange(this->result, {});
        auto work = std::move(this->active_work);
        auto outcome = this->task.outcome();
        UiText detail;
        if (result->report) {
            detail = result->summary;
        } else {
            detail = outcome.state == jobs::State::cancelled
                ? qcodex::desktop::ui_message(
                      "message.controller.request_cancelled_published_files_or_relationships_are_preserved")
                : outcome.state == jobs::State::failed
                ? failure(outcome.failure)
                : qcodex::desktop::ui_message("message.controller.export_scope_query_completed");
        }
        const bool execution = work->kind == Work::Kind::run;
        if (execution_notice) {
            if (result->report) {
                const auto &report = *result->report;
                if (report.cancelled) {
                    execution_notice->Cancelled(detail.value());
                } else if (report.failed || report.unsupported) {
                    execution_notice->Fail(
                        {"export_incomplete", detail.value(), diagnostics::FailureKind::error, {}, true},
                        detail.value());
                } else if (outcome.state == jobs::State::failed) {
                    // 逐项成果仍保留；报告或批次收尾失败也必须交付真实失败。
                    complete_notification(execution_notice, outcome, detail);
                } else {
                    execution_notice->Complete(detail.value());
                }
            } else {
                complete_notification(execution_notice, outcome, detail);
            }
            execution_updates.reset();
            execution_notice.reset();
        }
        if ((work->epoch == this->epoch || execution) && !this->closing) {
            this->is_busy = false;
            this->current_progress = -1;
            if (result->inspection && outcome.state == jobs::State::succeeded) {
                std::pair<std::vector<ExportGroupState>, QString> prepared_value;
                if (diagnostics::Failure prepared_failure; ![&]() -> bool {
                    std::vector<ExportGroupState> groups;
                    for (const auto &info : result->inspection->groups) {
                        ExportGroupState group;
                        group.info = info;
                        auto factory = group.info.binding.default_exporter;
                        const auto saved = this->preferences.choices.find(choice_key(group));
                        if (saved != this->preferences.choices.end() &&
                            std::ranges::find(group.info.exporters, saved->second, &exporting::ExporterInfo::id) !=
                                group.info.exporters.end()) {
                            factory = saved->second;
                        }
                        if (!load_factory(group, std::move(factory), prepared_failure)) {
                            return false;
                        }

                        groups.push_back(std::move(group));
                    }
                    QString filename = "{name}";
                    if (result->inspection->total == 1 && !groups.empty()) {
                        std::string name;
                        if (!exporting::output_name(
                                "{name}", groups[0].info.sample_name, 1, false, name, prepared_failure)) {
                            return false;
                        }
                        filename = QString::fromStdString(name);
                    }
                    prepared_value = std::pair{std::move(groups), std::move(filename)};
                    return true;
                }()) {
                    outcome = {jobs::State::failed, prepared_failure};
                    detail = ui_text(prepared_failure.message);
                    this->status_text = detail;
                } else {
                    auto [groups, filename] = std::move(prepared_value);
                    this->inspection = std::move(result->inspection);
                    if (this->request && this->request->scope.kind == exporting::ScopeKind::filter) {
                        this->request->scope.generation = this->inspection->generation;
                    }
                    this->parameter_rows.bind(nullptr);
                    this->export_groups = std::move(groups);
                    this->active = 0;
                    this->filename = std::move(filename);
                    emit settingsChanged();
                    if (!this->export_groups.empty()) {
                        this->parameter_rows.bind(&this->export_groups[0]);
                    }
                    this->scope_text += ui_message("message.controller.assets_unsupported",
                        {this->inspection->total, this->inspection->unsupported});
                    this->status_text = ui_message(
                        "message.controller.choose_an_output_directory_and_formats_for_each_group_then_start_the_export");
                    emit groupsChanged();
                    if (shortcut) {
                        const auto requested = std::exchange(shortcut, {})->exporter_id.toStdString();
                        diagnostics::Failure selection_failure;
                        bool selected = !export_groups.empty();
                        for (auto &group : export_groups) {
                            const auto &factories = group.info.exporters;
                            auto found = std::ranges::find(factories, requested, &exporting::ExporterInfo::id);
                            // Preserve the existing extension-based desktop invocation.
                            if (found == factories.end()) {
                                found = std::ranges::find(factories, requested, &exporting::ExporterInfo::format);
                            }
                            if (found == factories.end() || !load_factory(group, found->id, selection_failure)) {
                                selected = false;
                                break;
                            }
                        }
                        if (selected) {
                            if (!export_groups.empty()) {
                                parameter_rows.bind(&export_groups[0]);
                            }
                            const auto generation = epoch;
                            QTimer::singleShot(0, this, [this, generation] {
                                if (generation == epoch && is_open) {
                                    start();
                                }
                            });
                        } else {
                            status_text = selection_failure.code.empty()
                                ? QStringLiteral("Selected exporter is not bound to this scope")
                                : ui_text(selection_failure.message);
                        }
                    }
                }
            } else if (result->report) {
                this->report_text = result->summary;
                this->published_report_url =
                    QUrl::fromLocalFile(QString::fromStdWString(result->report->report_path.native()));
                this->status_text = result->report->cancelled
                    ? qcodex::desktop::ui_message("message.controller.export_cancelled_published_files_are_preserved")
                    : outcome.state == jobs::State::succeeded
                    ? qcodex::desktop::ui_message("message.controller.export_completed")
                    : qcodex::desktop::ui_message(
                          "message.controller.export_finished_with_failed_or_unsupported_items");
            } else {
                this->status_text = detail;
            }
            emit changed();
        } else if (execution) {
            this->is_busy = false;
            emit changed();
        }
    }
    void ExportController::poll() {
        settle_save();
        settle_picker();
        if (this->active_work) {
            if (!operation_ready) {
                return;
            }
            operation_ready = false;
            operation_terminal.reset();
            this->result = std::make_unique<Result>();
            if (this->active_work->kind == Work::Kind::run) {
                auto result = export_task.get();
                if (result.has_value()) {
                    this->result->report = std::move(result).value().report;
                    this->result->summary = report_summary(*this->result->report);
                }
                export_task = {};
            } else {
                auto result = query_task.get();
                if (result) {
                    *this->result = std::move(result).value();
                }
                query_task = {};
            }
            finish_result();
        }
        if (!this->pending) {
            if (!this->saving && !picker_loading) {
                this->timer.stop();
            }
            return;
        }
        this->active_work = std::move(this->pending);
        const auto work = *this->active_work;
        if (work.kind == Work::Kind::run) {
            execution_notice = application::Notification::CreateProgress(work.title.value());
            const auto notice = execution_notice;
            execution_updates = std::make_unique<NotificationUpdates>(this, [this, notice](const auto &) {
                if (!is_busy || closing) {
                    return;
                }
                const auto value = notice->Snapshot().progress;
                status_text = ui_text(value.detail);
                current_progress =
                    value.total && *value.total ? std::min(1., double(value.completed) / double(*value.total)) : -1.;
                emit changed();
            }, notice->Snapshot().id);
            export_task = this->exports.invoke_export(work.request,
                *this->inspection,
                {gui_dispatcher(this), interaction, [notice](const exporting::Progress &value) {
                application::NotificationProgress progress{value.stage,
                    value.current,
                    value.unit,
                    value.completed,
                    value.total,
                    value.stage == "plan" ? 1u : 2u,
                    2};
                notice->UpdateProgress(progress);
                notice->UpdateStep({value.stage, value.stage, std::move(progress)});
            }});
            this->task = export_task.view();
        } else {
            query_task = this->executor.launch(jobs::Lane::io,
                "background",
                [exports = &this->exports, catalog = &this->catalog, work](
                    jobs::TaskContext &context) -> tasks::Result<Result> {
                Result result;
                context.report({"inspect",
                    qcodex::localization::message("message.controller.checking_export_scope_and_capabilities"),
                    {}});
                qcodex::exporting::Inspection value;
                if (diagnostics::Failure value_failure; !exports->inspect(
                        work.request.installation, work.request.scope, value, value_failure, context.stop_token())) {
                    return value_failure;
                }
                result.inspection = std::move(value);
                return result;
            });
            this->task = query_task.view();
        }
        if (work.kind == Work::Kind::run) {
            observe_job(execution_notice, this->task);
        }
        operation_terminal = this->task.observe(gui_dispatcher(this), [this](jobs::Snapshot) {
            operation_ready = true;
            poll();
        });
        // 业务结算和进度由事件唤醒；此时仅配置保存/选择器仍可能需要原有计时。
        if (!saving && !picker_loading) {
            timer.stop();
        }
    }
    void ExportController::remember() {
        auto next = this->preferences;
        next.directory = this->output_directory.toStdString();
        next.individual_directories = this->use_individual_directories;
        next.existing = existing();
        next.stop_on_failure = this->settings.stop_on_failure;
        for (const auto &group : this->export_groups) {
            next.choices[choice_key(group)] = group.selection.exporter_id;
            qcodex::desktop::parameters::ParameterProfile decoded_value;
            if (diagnostics::Failure decoded_failure; !parameters::exchange::decode_checked(
                    group.exporter().settings.version, group.values, decoded_value, decoded_failure)) {
                this->save_error_text = ui_text(decoded_failure.message);
                emit saveChanged();
                return;
            }
            next.configurations[profile_key(group)] = std::move(decoded_value);
        }
        if (next == this->preferences) {
            return;
        }
        this->preferences = std::move(next);
        ++this->revision;
        this->save_delay.start();
        emit saveChanged();
    }
    void ExportController::start_save() {
        if (saving || revision == written) {
            return;
        }
        inflight = revision;
        const auto snapshot = preferences;
        qcodex::jobs::TaskHandle admitted_value;
        if (diagnostics::Failure admitted_failure; !this->executor.launch(
                jobs::Lane::io, [exports = &exports, snapshot](std::stop_token stop) -> tasks::Result<void> {
            for (const auto &[id, profile] : snapshot.configurations) {
                exporting::SettingsValue values;
                diagnostics::Failure values_failure;
                if (!parameters::exchange::encode(profile, values, values_failure)) {
                    return values_failure;
                }
                diagnostics::Failure validation_failure;
                if (!exports->remember_settings(id, values, validation_failure, profile.schema_version, stop)) {
                    return validation_failure;
                }
            }
            return {};
        }, admitted_value, admitted_failure)) {
            save_error_text = ui_text(admitted_failure.message);
            emit saveChanged();
            return;
        }
        save_task = std::move(admitted_value);
        saving = true;
        timer.start();
        emit saveChanged();
    }
    void ExportController::settle_save(bool reschedule) {
        if (!this->saving || !this->save_task.ready()) {
            return;
        }
        this->saving = false;
        const auto outcome = this->save_task.outcome();
        if (outcome.state == jobs::State::succeeded) {
            this->written = this->inflight;
            this->save_error_text.clear();
        } else {
            this->save_error_text = outcome.failure ? ui_text(outcome.failure->message) : failure(outcome.failure);
        }
        emit saveChanged();
        if (reschedule && this->written != this->revision && this->revision != this->inflight &&
            !this->save_delay.isActive()) {
            start_save();
        }
    }
    void ExportController::retrySave() {
        remember();
        if (!save_pending()) {
            ++this->revision;
        }
        this->save_delay.stop();
        start_save();
    }
    bool ExportController::flush() {
        save_delay.stop();
        if (saving) {
            save_task.wait();
            settle_save(false);
            save_delay.stop();
        }
        if (written == revision) {
            return true;
        }
        if (diagnostics::Failure saved_failure; ![&]() -> bool {
            for (const auto &[id, profile] : preferences.configurations) {
                exporting::SettingsValue values;
                if (!parameters::exchange::encode(profile, values, saved_failure)) {
                    return false;
                }
                if (!exports.remember_settings(id, values, saved_failure, profile.schema_version)) {
                    return false;
                }
            }
            return true;
        }()) {
            save_error_text = ui_text(saved_failure.message);
            emit saveChanged();
            return false;
        }
        written = revision;
        save_error_text.clear();
        emit saveChanged();
        return true;
    }
} // namespace qcodex::desktop
