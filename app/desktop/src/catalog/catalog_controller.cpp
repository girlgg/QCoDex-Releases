#include <qcodex/application/catalog.hpp>
#include "tasks/outcome.hpp"
#include "names/source_display_name.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "catalog_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/preview/window_previewer.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <QMetaObject>
#include <QPointer>
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace qcodex::desktop {
    struct CatalogView {
        catalog::CatalogPage page;
        std::optional<std::vector<catalog::CatalogSource>> sources;
    };

    namespace {
        UiText error_message(const jobs::Outcome &outcome) {
            return task_error(
                outcome, qcodex::desktop::ui_message("message.audio-controller.operation_did_not_complete"));
        }
        bool stale_cursor(const jobs::Outcome &outcome) {
            return outcome.failure && outcome.failure->code == "stale_cursor";
        }
        QString label(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
        QString label(const char *value) {
            return QString::fromUtf8(value);
        }
        QString label(const std::string &value) {
            return QString::fromStdString(value);
        }
        /// @brief 使用 FF 验收表已明确的原生名称；没有专用显示名时保留提供方原文。
        UiText fastfile_type_label(const asset::SourceTypeCount &type) {
            static constexpr std::pair<std::string_view, std::string_view> names[] = {
                {"aipaths", "ui.AssetType.aipaths"},
                {"animclass", "ui.AssetType.animclass"},
                {"animpkg", "ui.AssetType.animpkg"},
                {"col_map", "ui.AssetType.col_map"},
                {"computeshader", "ui.AssetType.computeshader"},
                {"domainshader", "ui.AssetType.domainshader"},
                {"fx_map", "ui.AssetType.fx_map"},
                {"gfx_map", "ui.AssetType.gfx_map"},
                {"glass_map", "ui.AssetType.glass_map"},
                {"hullshader", "ui.AssetType.hullshader"},
                {"libshader", "ui.AssetType.libshader"},
                {"localize", "ui.AssetType.localize"},
                {"luafile", "ui.AssetType.luafile"},
                {"map_ents", "ui.AssetType.map_ents"},
                {"navmesh", "ui.AssetType.navmesh"},
                {"netconststrings", "ui.AssetType.netconststrings"},
                {"physicsasset", "ui.AssetType.physics_asset"},
                {"physicsdebugdata", "ui.AssetType.physics_debug_data"},
                {"physicsfxpipeline", "ui.AssetType.physicsfxpipeline"},
                {"physicsfxshape", "ui.AssetType.physics_fx_shape"},
                {"physicslibrary", "ui.AssetType.physics_library"},
                {"physicssfxeventasset", "ui.AssetType.physics_sfx_event"},
                {"physicsvfxeventasset", "ui.AssetType.physics_vfx_event"},
                {"pixelshader", "ui.AssetType.pixelshader"},
                {"rawfile", "ui.AssetType.rawfile"},
                {"serializedshader", "ui.AssetType.serializedshader"},
                {"soundbank", "ui.AssetType.soundbank"},
                {"soundbanklist", "ui.AssetType.soundbanklist"},
                {"soundbankpackage", "ui.AssetType.soundbankpackage"},
                {"soundbanktransient", "ui.AssetType.soundbanktransient"},
                {"soundevent", "ui.AssetType.soundevent"},
                {"stringtable", "ui.AssetType.stringtable"},
                {"techset", "ui.AssetType.techset"},
                {"tileshader", "ui.AssetType.tileshader"},
                {"vertexshader", "ui.AssetType.vertexshader"},
                {"weapon", "ui.AssetType.weapon"},
                {"weaponblueprint", "ui.AssetType.weaponblueprint"},
                {"xmodelsurfs", "ui.AssetType.model_surface_set"},
            };
            if (type.native_name) {
                const auto name =
                    std::ranges::find(names, *type.native_name, &std::pair<std::string_view, std::string_view>::first);
                if (name != std::ranges::end(names)) {
                    return ui_message(name->second);
                }
                return *type.native_name;
            }
            if (!type.display_name.empty()) {
                return type.display_name;
            }
            return type.native_id.empty() ? type.type_id : type.native_id;
        }
        void finish_read(const std::shared_ptr<application::Notification> &observation,
            const jobs::Outcome &outcome,
            bool current,
            const UiText &error) {
            if (current && outcome.state == jobs::State::succeeded && !error.isEmpty()) {
                complete_notification(
                    observation, task_failure(diagnostics::Failure{"preview_publish_failed", error.value()}), error);
            } else {
                complete_notification(observation,
                    outcome,
                    !current && outcome.state == jobs::State::succeeded
                        ? qcodex::desktop::ui_message("message.catalog-controller.result_expired_it_was_not_published")
                        : QString{});
            }
        }
    } // namespace
    CatalogController::CatalogController(const catalog::Service &service,
        application::LoadSession &loading,
        const preview::Service &previews,
        PreviewPreferences &preview_preferences,
        MediaWorkspace &media,
        const exporting::Service &exports,
        names::ImportStatusReader audit,
        jobs::Executor &executor,
        bool primary,
        QObject *parent)
        : QObject(parent), service(service), loading(loading), primary(primary), previews(previews), jobs(executor),
          media_workspace(media), parameters(previews, preview_preferences, this),
          export_controller(exports, service, executor, this), reference_controller(service,
                                                                   executor,
                                                                   [this](const catalog::CatalogEntry &entry) {
                                                                       preview_reference_entry(entry);
                                                                   },
                                                                   this),
          model(this), file_names_controller(service, std::move(audit), executor, this),
          audio_controller(previews, export_controller, executor, this),
          animation_controller(previews, executor, this) {
        connect(&data_preview, &DataPreviewModel::fieldReadFailed, this, [this](const QString &reason) {
            raw_error = ui_text(localization::Text(reason.toStdString()));
            emit changed();
        });
        connect(&data_preview,
            &DataPreviewModel::referencedAssetRequested,
            &reference_controller,
            &ReferenceController::preview_asset);
        if (primary) {
            for (const auto kind : {MediaDocument::Kind::model, MediaDocument::Kind::map, MediaDocument::Kind::material}) {
                connect(&media_workspace.document(kind).inspector(),
                    &MaterialInspector::sourceAssetRequested,
                    this,
                    [this](const asset::AssetRef &ref) {
                        read_original_asset(ref, {});
                    });
            }
        }
        show_map = !this->primary;
        struct Delivery {
            std::mutex mutex;
            application::ScanSnapshot latest;
            bool queued = false;
        };
        const auto delivery = std::make_shared<Delivery>();
        const QPointer<CatalogController> guard(this);
        scan_subscription = this->loading.subscribe_scan([guard, delivery](const application::ScanSnapshot &snapshot) {
            {
                const std::lock_guard lock(delivery->mutex);
                if (snapshot.revision <= delivery->latest.revision) {
                    return;
                }
                delivery->latest = snapshot;
                if (delivery->queued) {
                    return;
                }
                delivery->queued = true;
            }
            if (guard) {
                QMetaObject::invokeMethod(guard, [guard, delivery] {
                    application::ScanSnapshot snapshot;
                    {
                        const std::lock_guard lock(delivery->mutex);
                        snapshot = delivery->latest;
                        delivery->queued = false;
                    }
                    if (guard) {
                        guard->apply_scan(snapshot);
                    }
                }, Qt::QueuedConnection);
            }
        });
        connect(&this->model, &AssetModel::checksChanged, this, &CatalogController::changed);
        page_refresh_timer.setSingleShot(true);
        page_refresh_timer.setTimerType(Qt::PreciseTimer);
        connect(&page_refresh_timer, &QTimer::timeout, this, [this] {
            if (!page_refresh_pending || is_querying || closing || view_paused || !current_installation) {
                return;
            }
            query({},
                retry_page                    ? retry_page
                    : current_page_number > 1 ? std::optional{current_page_number}
                                              : std::nullopt,
                true,
                page_refresh_names);
        });
        connect(&file_names_controller, &FileNamesController::namesChanged, this, &CatalogController::reloadNames);
    }
    CatalogController::~CatalogController() {
        closing = true;
        reset_page_refresh();
        scan_subscription.reset();
        names_subscription.reset();
        ++text_epoch;
        cancel_records();
        for (const auto &read : record_reads) {
            read.session.wait_idle();
        }
        finish_records();
        for (const auto &task : this->tasks) {
            task.cancel();
        }
        for (const auto &task : this->tasks) {
            task.wait();
        }
    }
    void CatalogController::reap() {
        std::erase_if(this->tasks, [](const auto &task) {
            return task.ready();
        });
    }
    QString CatalogController::installation_name() const {
        if (!current_installation) {
            return {};
        }
        return label(current_installation->identity.family_id) + QStringLiteral(" / ") +
            label(current_installation->identity.format_version);
    }
    QString CatalogController::load_state() const {
        if (!current_installation) {
            return "disconnected";
        }
        if (is_busy) {
            return background_refresh ? "updating" : "loading";
        }
        if (is_querying) {
            return "querying";
        }
        if (!load_error().isEmpty()) {
            return "failed";
        }
        if (load_cancelled && !this->model.rowCount()) {
            return "cancelled";
        }
        if (!has_catalog) {
            return "unbuilt";
        }
        if (!total_asset_count) {
            return "empty";
        }
        return this->model.rowCount() ? "ready" : "unmatched";
    }
    void CatalogController::clear_selection() {
        parameters.set_origin({}, {});
        cancel_records();
        selection_row = -1;
        if (text_observation) {
            text_observation->RequestCancel();
        }
        ++text_epoch;
        text_task.cancel();
        is_reading = false;
        is_text_loaded = false;
        selected_ref.reset();
        selected_index.clear();
        text_preview.reset();
        text_error_text.clear();
    }
    void CatalogController::set_installation(source::SourceContext installation, bool reuse_index) {
        const bool keep_refresh = reuse_index && current_installation &&
            current_installation->input == installation.input && !last_refresh_time.isEmpty();
        cancel_original_asset();
        data_preview.show({});
        scan_active_seen = view_paused = false;
        first_publication_seen = false;
        domain_publications.clear();
        cancel_display_names();
        pending_locate.clear();

        ++refresh_epoch;
        ++query_epoch;
        query_task.cancel();
        count_task.cancel();
        is_counting = false;
        count_error_text.clear();
        reset_page_refresh();
        query_started.invalidate();
        source_status_revision = 1;
        published_source_status_revision = published_source_count = 0;
        closing = false;
        current_installation = std::move(installation);
        is_busy = is_querying = cancellation_requested = false;
        current_progress = -1;
        status_text.clear();
        summary_text.clear();
        query_error_text.clear();
        asset_type_groups.clear();
        const auto formats = current_installation->formats();
        browse_native_types = std::ranges::any_of(formats, [](const auto &identity) {
            return identity.family_id == "fastfile";
        });
        std::set<std::string> grouped_types;
        for (const auto &[kind, name] : {std::pair{"model", qcodex::desktop::ui_message("ui.AssemblyPane.model")},
                 {"material", qcodex::desktop::ui_message("message.catalog-controller.material")},
                 {"image", qcodex::desktop::ui_message("message.catalog-controller.texture")},
                 {"audio", qcodex::desktop::ui_message("ui.AudioPane.audio")},
                 {"animation", qcodex::desktop::ui_message("ui.Main.animation")},
                 {"data", qcodex::desktop::ui_message("ui.DataPreview.title")}}) {
            if (browse_native_types && std::string_view(kind) == "data") {
                continue;
            }
            std::vector<std::string> types;
            for (const auto &identity : formats) {
                for (auto &type : previews.native_types(identity, {std::string("qcodex.preview.input.") + kind, 1})) {
                    if (grouped_types.insert(type).second) {
                        types.push_back(std::move(type));
                    }
                }
            }
            if (!types.empty()) {
                asset_type_groups.push_back({kind, name, std::move(types)});
            }
        }
        auto_refresh_pending = this->primary && !reuse_index;
        has_catalog = background_refresh = load_cancelled = false;
        total_asset_count = 0;
        if (!keep_refresh) {
            refresh_error.clear();
            this->sources_verified = false;
            last_refresh_time.clear();
        }
        is_search_ready = true;
        indexed_names.reset();
        catalog_sources.clear();
        matching_count = 0;
        this->query_ms = 0;
        first_page_ms = first_assets_ms = -1;
        first_page_timer.start();
        file_names_controller.set_installation(this->primary ? current_installation : std::nullopt);
        reference_controller.set_installation(current_installation);
        this->model.clear_checks();
        export_controller.set_installation(current_installation);
        this->cursor.reset();
        this->previous_cursor.reset();
        current_page_number = 1;
        this->matched_exact = true;
        matched_count = 0;
        published_generation = 0;
        this->filter = {};
        other_search_text.clear();
        source_rows.clear();
        type_rows.clear();
        diagnostic_rows.clear();
        clear_selection();
        this->model.replace({});
        emit catalogChanged();
        emit typesChanged();
        emit installationChanged();
        emit filtersChanged();
        query({}, {}, false, !reuse_index || keep_refresh);
    }
    void CatalogController::cancelPending() {
        resume_scan = this->primary && is_busy;
        if (this->primary) {
            this->loading.cancel();
        }
        cancel_display_names();
        pending_locate.clear();
        media_workspace.suspend();
        emit mediaNamesSuspended();
        closing = true;
        auto_refresh_pending = false;
        reset_page_refresh();
        reference_controller.suspend();
        export_controller.suspend();
        file_names_controller.prepare_close();
        audio_controller.suspend();
        animation_controller.suspend();

        if (is_busy) {
            status_text =
                qcodex::desktop::ui_message("message.catalog-controller.catalog_refresh_cancellation_requested");
        }
        if (is_querying) {
            query_error_text = qcodex::desktop::ui_message("message.catalog-controller.catalog_query_cancelled");
        }
        ++refresh_epoch;
        ++query_epoch;
        query_task.cancel();
        count_task.cancel();
        is_counting = false;
        count_error_text.clear();
        is_busy = is_querying = cancellation_requested = false;
        cancel_original_asset();
        cancel_records();
        cancelText();
        for (const auto &task : this->tasks) {
            task.cancel();
        }
        emit changed();
    }
    void CatalogController::resumePending() {
        closing = false;
        media_workspace.resume();
        reference_controller.resume();
        export_controller.resume();
        audio_controller.refreshNames();
        animation_controller.refreshNames();
        emit mediaNamesChanged();
        file_names_controller.resume();
        if (std::exchange(resume_scan, false)) {
            auto_refresh_pending = true;
        }
        if (current_installation) {
            query();
        }
    }
    void CatalogController::clear_installation() {
        cancel_original_asset();
        data_preview.show({});
        cancel_display_names();
        pending_locate.clear();
        auto_refresh_pending = has_catalog = background_refresh = load_cancelled = false;
        total_asset_count = 0;
        refresh_error.clear();
        this->sources_verified = false;
        is_search_ready = true;
        indexed_names.reset();
        catalog_sources.clear();
        last_refresh_time.clear();
        matching_count = 0;
        this->query_ms = 0;
        first_page_ms = first_assets_ms = -1;
        ++refresh_epoch;
        ++query_epoch;
        query_task.cancel();
        count_task.cancel();
        is_counting = false;
        count_error_text.clear();
        is_busy = is_querying = cancellation_requested = false;
        closing = false;
        reset_page_refresh();
        query_started.invalidate();
        source_status_revision = 1;
        published_source_status_revision = published_source_count = 0;
        current_installation.reset();
        file_names_controller.set_installation({});
        reference_controller.set_installation({});
        this->model.clear_checks();
        export_controller.set_installation({});
        this->cursor.reset();
        this->previous_cursor.reset();
        current_page_number = 1;
        this->matched_exact = true;
        matched_count = 0;
        published_generation = 0;
        this->filter = {};
        other_search_text.clear();
        source_rows.clear();
        type_rows.clear();
        diagnostic_rows.clear();
        summary_text.clear();
        status_text.clear();
        query_error_text.clear();
        clear_selection();
        this->model.replace({});
        emit catalogChanged();
        emit typesChanged();
        emit installationChanged();
        emit filtersChanged();
        emit changed();
    }
    void CatalogController::refreshAll() {
        refresh({});
    }
    void CatalogController::refreshFiles(const QList<QUrl> &files) {
        if (files.empty()) {
            return;
        }
        std::vector<std::filesystem::path> paths;
        for (const auto &url : files) {
            if (!url.isLocalFile() || url.toLocalFile().isEmpty()) {
                status_text = qcodex::desktop::ui_message("message.catalog-controller.select_a_local_ff_source_file");
                emit changed();
                return;
            }
            paths.emplace_back(url.toLocalFile().toStdWString());
        }
        refresh(std::move(paths));
    }
    void CatalogController::indexNames(bool retryFailed) {
        if (this->primary) {
            file_names_controller.request(retryFailed);
        }
    }
    void CatalogController::refresh(std::vector<std::filesystem::path> paths, bool background) {
        if (!current_installation || closing) {
            return;
        }
        load_cancelled = view_paused = false;
        cancellation_requested = false;
        display_names_paused = false;
        if (this->loading.refresh(std::move(paths),
                this->primary ? std::optional{!file_names_controller.paused()} : std::nullopt,
                background)) {
            auto_refresh_pending = false;
            refresh_error.clear();
            query_error_text.clear();
        }
    }
    void CatalogController::apply_scan(const application::ScanSnapshot &snapshot) {
        if (snapshot.revision <= scan_revision) {
            return;
        }
        scan_revision = snapshot.revision;
        if (closing || !current_installation || !snapshot.installation ||
            *snapshot.installation != *current_installation) {
            return;
        }
        if (view_paused && !this->primary) {
            return;
        }
        const bool was_active = scan_active_seen;
        scan_active_seen = snapshot.active;
        if (snapshot.active && !was_active) {
            load_cancelled = false;
            is_busy = true;
            background_refresh = snapshot.background;
            indexed_names.reset();
            cancellation_requested = false;
            if (this->primary) {
                file_names_controller.catalog_busy(true);
            }
        }
        if (this->primary && snapshot.notification && snapshot.task.valid() &&
            scan_notification != snapshot.notification) {
            scan_notification = snapshot.notification;
            // 业务进度和终态由 LoadSession 写入；这里只观察暂停确认和执行耗时。
            observe_job(scan_notification, snapshot.task);
        }
        is_busy = snapshot.active;
        cancellation_requested = snapshot.cancel_requested && snapshot.active;
        current_progress = snapshot.progress.total
            ? (*snapshot.progress.total ? double(snapshot.progress.completed) / double(*snapshot.progress.total) : 1.0)
            : -1;
        if (snapshot.active) {
            status_text = ui_text(application::catalog_progress_text(snapshot.progress));
            if (snapshot.progress.total) {
                status_text +=
                    QStringLiteral(" · %1 / %2").arg(snapshot.progress.completed).arg(*snapshot.progress.total);
            }
        }
        const auto domain = assembly_mode ? "assembly" : show_map ? "map" : "";
        bool published = false, sources_changed = false;
        for (const auto &[name, count] : snapshot.publications) {
            if (domain_publications[name] != count) {
                domain_publications[name] = count;
                sources_changed = true;
                if (domain[0] == 0 || name == domain) {
                    published = true;
                }
            }
        }
        if (sources_changed) {
            ++source_status_revision;
        }
        if (published) {
            invalidate_page(false, true, !std::exchange(first_publication_seen, true));
        }
        if (!snapshot.active && (was_active || snapshot.result)) {
            auto terminal = snapshot.outcome;
            UiText detail;
            if (snapshot.result) {
                const auto &result = *snapshot.result;
                detail = result.cancelled
                    ? qcodex::desktop::ui_message(
                          "message.catalog-controller.asset_loading_cancelled_updated_reused_published_sources_and_names_remain_available",
                          {result.indexed, result.reused})
                    : qcodex::desktop::ui_message(
                          "message.catalog-controller.catalog_refresh_finished_updated_reused_failed_removed",
                          {result.indexed, result.reused, result.failed, result.removed});
            } else {
                detail = terminal.state == jobs::State::cancelled
                    ? qcodex::desktop::ui_message(
                          "message.catalog-controller.asset_loading_cancelled_published_sources_and_names_remain_available")
                    : error_message(terminal);
            }
            if (snapshot.result && terminal.state == jobs::State::failed) {
                detail += QStringLiteral(" ") + error_message(terminal);
            }
            status_text = detail;
            current_progress = -1;
            cancellation_requested = false;
            load_cancelled = terminal.state == jobs::State::cancelled;
            refresh_error = terminal.state == jobs::State::failed ? detail : QString{};
            if (snapshot.result) {
                const auto &report = *snapshot.result;
                this->sources_verified = report.status.complete && report.status.freshness == "current";
                if (this->primary) {
                    indexed_names = report.names;
                }
                last_refresh_time = {{"queryIndexesMs", report.query_indexes_ms},
                    {"namesFinishMs", report.names_finish_ms},
                    {"checkpointMs", report.checkpoint_ms},
                    {"totalMs", report.total_ms},
                    {"prepareMs", report.prepare_ms},
                    {"discoverMs", report.discover_ms},
                    {"checkMs", report.check_ms},
                    {"indexMs", report.index_ms},
                    {"publishMs", report.publish_ms},
                    {"commitMs", report.commit_ms},
                    {"firstPublishMs", report.first_publish_ms},
                    {"entriesMs", report.entries_ms},
                    {"entryPrepareMs", report.entry_prepare_ms},
                    {"entrySqlMs", report.entry_sql_ms},
                    {"objectsMs", report.objects_ms},
                    {"verifyMs", report.verify_ms},
                    {"parserWorkMs", report.parser_work_ms},
                    {"queueWaitWorkMs", report.queue_wait_ms},
                    {"writerWaitMs", report.writer_wait_ms},
                    {"transportWorkMs", report.transport_work_ms},
                    {"inputHashWorkMs", report.input_hash_work_ms},
                    {"patchWorkMs", report.patch_work_ms},
                    {"directoryWorkMs", report.directory_work_ms},
                    {"commits", qulonglong(report.commits)},
                    {"checkpoints", qulonglong(report.checkpoints)},
                    {"checkpointComplete", report.checkpoint_complete},
                    {"spilledSources", qulonglong(report.spilled_sources)},
                    {"cacheMisses", qulonglong(report.cache_misses)},
                    {"cacheWrites", qulonglong(report.cache_writes)},
                    {"namesReady", report.names_ready},
                    {"business",
                        QVariantMap{{"requested", qulonglong(report.business.requested)},
                            {"processed", qulonglong(report.business.processed)},
                            {"reused", qulonglong(report.business.reused)},
                            {"unavailable", qulonglong(report.business.unavailable)},
                            {"failed", qulonglong(report.business.failed)},
                            {"ready", report.business.ready},
                            {"namesRead", qulonglong(report.business.names_read)},
                            {"namesReused", qulonglong(report.business.names_reused)},
                            {"namesFailed", qulonglong(report.business.names_failed)},
                            {"cancelled", report.business.cancelled}}},
                    {"businessMs", report.business_ms},
                    {"preparationBudgetBytes", qulonglong(report.preparation_budget)},
                    {"preparationPeakBytes", qulonglong(report.preparation_peak)},
                    {"preparationsPeak", qulonglong(report.preparations_peak)},
                    {"discovered", qulonglong(report.discovered)},
                    {"indexed", qulonglong(report.indexed)},
                    {"reused", qulonglong(report.reused)},
                    {"failed", qulonglong(report.failed)},
                    {"removed", qulonglong(report.removed)},
                    {"changed", report.changed}};
            }
            if (this->primary &&
                ((indexed_names && indexed_names->changed) ||
                    (snapshot.result && (snapshot.result->changed || snapshot.result->business.processed)))) {
                media_workspace.refreshNames();
                audio_controller.refreshNames();
                animation_controller.refreshNames();
                emit mediaNamesChanged();
            }
            notify_sources_ready();
            if (this->primary) {
                file_names_controller.catalog_busy(false);
            }
            if (this->primary && this->sources_verified && snapshot.result && snapshot.result->source &&
                *snapshot.result->source != *current_installation) {
                const auto epoch = refresh_epoch;
                QTimer::singleShot(0, this, [this, epoch, refreshed = *snapshot.result->source] {
                    if (!closing && refresh_epoch == epoch && current_installation) {
                        const auto previous = *current_installation;
                        emit catalogBindingChanged(previous, refreshed);
                    }
                });
            }
            // 失败或取消也可能已有提交；未暂停的列表仍读取最终成果与来源诊断。
            invalidate_page(true, true, true);
        }
        emit changed();
    }
    void CatalogController::notify_sources_ready() {
        if (!this->primary) {
            return;
        }
        if (indexed_names) {
            file_names_controller.sources_indexed(catalog_sources, *indexed_names);
            indexed_names.reset();
        } else {
            file_names_controller.sources_ready(catalog_sources, false);
        }
    }
    void CatalogController::cancelRefresh() {
        if (!is_busy || cancellation_requested) {
            return;
        }
        cancellation_requested = true;
        this->loading.cancel();
        file_names_controller.pause_updates();
        status_text = qcodex::desktop::ui_message("message.catalog-controller.cancelling_task");
        emit changed();
    }
    void CatalogController::cancelLoading() {
        cancel_display_names();
        auto_refresh_pending = false;
        view_paused = true;
        cancelQuery();
        if (!this->primary) {
            load_cancelled = true;
            is_busy = false;
            status_text = qcodex::desktop::ui_message(
                "message.catalog-controller.catalog_view_update_cancelled_asset_scanning_continues");
            emit changed();
            return;
        }
        if (!is_busy) {
            ++refresh_epoch;
        }
        cancelRefresh();
    }
    void CatalogController::set_assembly_types(std::vector<std::string> characters, std::vector<std::string> weapons) {
        assembly_mode = true;
        show_map = false;
        assembly_characters = std::move(characters);
        assembly_weapons = std::move(weapons);
    }
    void CatalogController::searchAssembly(const QString &text, bool characters, bool weapons) {
        QStringList types;
        if (characters) {
            for (const auto &type : assembly_characters) {
                types.push_back(QString::fromStdString(type));
            }
        }
        if (weapons) {
            for (const auto &type : assembly_weapons) {
                types.push_back(QString::fromStdString(type));
            }
        }
        search(text, types, {});
    }
    QVariantList CatalogController::root_rows() const {
        QVariantList rows;
        for (int i = 0; i < this->model.rowCount(); ++i) {
            const auto &entry = *this->model.entry(i);
            const auto &names = entry.display_names;
            rows.push_back(QVariantMap{{"id", QString::fromStdString(entry.ref.asset_id)},
                {"revision", QString::fromStdString(entry.ref.source_revision)},
                {"generation", qulonglong(entry.ref.source_generation)},
                {"title", QString::fromStdString(entry.name)},
                {"internalName", QString::fromStdString(names ? names->internal_name : entry.name)},
                {"englishName", QString::fromStdString(names && names->english ? names->english->text : std::string{})},
                {"chineseName", QString::fromStdString(names && names->chinese ? names->chinese->text : std::string{})},
                {"source", QString::fromStdString(entry.source_name)},
                {"kind",
                    std::ranges::find(assembly_characters, entry.ref.type_id) != assembly_characters.end()
                        ? QStringLiteral("characterRoot")
                        : QStringLiteral("weaponRoot")},
                {"typeId", QString::fromStdString(entry.ref.type_id)}});
        }
        return rows;
    }
    QVariant CatalogController::assemblyReference(const QString &id) const {
        const auto asset_id = id.toStdString();
        for (int i = 0; i < model.rowCount(); ++i) {
            const auto &entry = *model.entry(i);
            if (entry.ref.asset_id == asset_id) {
                return QVariant::fromValue(entry.ref);
            }
        }
        return {};
    }
    catalog::CatalogQuery CatalogController::browser_query() const {
        auto request = this->filter;
        request.include_summary = true;
        if (show_map && current_installation) {
            request.domain = "map";
            request.type_ids =
                this->previews.native_types(current_installation->identity, {"qcodex.preview.input.scene", 1});
        }
        if (assembly_mode) {
            request.type_ids = assembly_characters;
            request.type_ids.insert(request.type_ids.end(), assembly_weapons.begin(), assembly_weapons.end());
            if (!request.type_ids.empty()) {
                request.domain = "assembly";
            }
            if (!this->filter.type_ids.empty()) {
                std::erase_if(request.type_ids, [&](const auto &type) {
                    return std::ranges::find(this->filter.type_ids, type) == this->filter.type_ids.end();
                });
            }
        }
        if (!show_map && !assembly_mode && !browse_native_types) {
            request.type_ids.clear();
            for (const auto &group : asset_type_groups) {
                request.type_ids.insert(request.type_ids.end(), group.types.begin(), group.types.end());
            }
            if (!this->filter.type_ids.empty()) {
                std::erase_if(request.type_ids, [&](const auto &type) {
                    return std::ranges::find(this->filter.type_ids, type) == this->filter.type_ids.end();
                });
            }
        }
        return request;
    }
    int CatalogController::filtered_type_count() const {
        auto count = static_cast<int>(filter.type_ids.size());
        for (const auto &group : asset_type_groups) {
            const auto checked = std::ranges::count_if(group.types, [&](const auto &type) {
                return std::ranges::find(filter.type_ids, type) != filter.type_ids.end();
            });
            if (checked > 1) {
                count -= static_cast<int>(checked - 1);
            }
        }
        return count;
    }
    void CatalogController::publish_types(const std::vector<asset::SourceTypeCount> &matching) {
        QVariantList choices;
        std::map<std::string, UiText> names;
        std::map<std::string_view, const asset::SourceTypeCount *> by_id;
        for (const auto &type : matching) {
            by_id.emplace(type.type_id, &type);
        }
        const auto append =
            [&](const std::string &id, const UiText &name, const std::vector<std::string> &types, int priority) {
            QStringList ids, keywords;
            qulonglong count = 0;
            for (const auto &type : types) {
                ids.push_back(label(type));
                names.emplace(type, name);
                if (const auto found = by_id.find(type); found != by_id.end()) {
                    const auto &match = *found->second;
                    count += match.declared_slots;
                    keywords.push_back(label(type));
                    keywords.push_back(label(match.native_id));
                    if (match.native_name) {
                        keywords.push_back(label(*match.native_name));
                    }
                }
            }
            if (count > 0) {
                choices.push_back(QVariantMap{{"id", label(id)},
                    {"ids", ids},
                    {"name", name},
                    {"count", count},
                    {"priority", priority},
                    {"keywords", keywords}});
            }
        };
        if (!show_map && !assembly_mode) {
            int priority = 0;
            for (const auto &group : asset_type_groups) {
                append(group.id, group.name, group.types, priority++);
            }
            if (browse_native_types) {
                for (const auto &type : matching) {
                    if (!names.contains(type.type_id)) {
                        append(type.type_id, fastfile_type_label(type), {type.type_id}, priority);
                    }
                }
            }
        }
        this->model.set_type_labels(std::move(names));
        if (type_rows != choices) {
            type_rows = std::move(choices);
            emit typesChanged();
        }
    }
    void CatalogController::change_map_mode(bool maps) {
        if (assembly_mode) {
            maps = false;
        } else if (!this->primary) {
            maps = true;
        }
        if (show_map == maps) {
            return;
        }
        cancel_display_names();
        show_map = maps;
        std::swap(this->filter.text, other_search_text);
        pending_locate.clear();
        clear_selection();
        this->cursor.reset();
        this->previous_cursor.reset();
        current_page_number = 1;
        matched_count = 0;
        this->matched_exact = true;
        this->model.replace({});
        emit filtersChanged();
        emit pageChanged();
        emit changed();
    }
    void CatalogController::setMapMode(bool maps) {
        if (closing || show_map == maps) {
            return;
        }
        change_map_mode(maps);
        query();
    }
    void CatalogController::search(const QString &text, const QStringList &types, const QString &source) {
        pending_locate.clear();
        std::vector<std::string> selected;
        for (const auto &type : types) {
            selected.push_back(type.toStdString());
        }
        std::ranges::sort(selected);
        selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
        if (this->filter.text == text.toStdString() && this->filter.type_ids == selected &&
            this->filter.source_id == source.toStdString() && query_error_text.isEmpty() && !view_paused) {
            return;
        }
        load_cancelled = view_paused = false;
        if ((this->filter.text != text.toStdString() || this->filter.source_id != source.toStdString()) &&
            !type_rows.empty()) {
            type_rows.clear();
            emit typesChanged();
        }
        this->filter.text = text.toStdString();
        this->filter.type_ids = std::move(selected);
        this->filter.source_id = source.toStdString();
        emit filtersChanged();
        query();
    }
    void CatalogController::choose_kind(int kind) {
        request_browser();
        constexpr std::string_view domains[] = {
            "qcodex.preview.input.model", "qcodex.preview.input.animation", "qcodex.preview.input.audio"};
        if (closing || !current_installation || kind < 0 || std::size_t(kind) >= std::size(domains)) {
            navigation_failed(qcodex::desktop::ui_message("message.catalog-controller.select_an_asset_source_first"));
            return;
        }
        auto types = this->previews.native_types(current_installation->identity, {std::string(domains[kind]), 1});
        if (types.empty()) {
            navigation_failed(qcodex::desktop::ui_message(
                "message.catalog-controller.this_game_has_no_registered_preview_types_in_this_category"));
            return;
        }
        change_map_mode(false);
        pending_locate.clear();
        this->filter.type_ids = std::move(types);
        emit filtersChanged();
        query();
    }
    void CatalogController::locate_asset(const QString &value) {
        request_browser();
        if (closing || !current_installation || value.isEmpty()) {
            return;
        }
        change_map_mode(false);
        clear_selection();
        pending_locate = value.toStdString();
        this->filter.text = "asset:" + pending_locate;
        this->filter.type_ids.clear();
        this->filter.source_id.clear();
        this->filter.name_key.reset();
        emit filtersChanged();
        query();
    }
    void CatalogController::nextPage() {
        if ((!is_querying || query_is_automatic) && this->cursor) {
            query(this->cursor);
        }
    }
    void CatalogController::previousPage() {
        if ((!is_querying || query_is_automatic) && this->previous_cursor) {
            query(this->previous_cursor);
        }
    }
    void CatalogController::jumpPage(const QString &value) {
        if ((is_querying && !query_is_automatic) || !current_installation) {
            return;
        }
        bool ok = false;
        const auto number = value.trimmed().toULongLong(&ok);
        if (!ok || !number || number > UINT32_MAX) {
            query_error_text =
                qcodex::desktop::ui_message("message.catalog-controller.enter_an_integer_page_number_starting_at_1");
            emit changed();
            return;
        }
        if (this->matched_exact && number > total_pages()) {
            query_error_text = qcodex::desktop::ui_message(
                "message.catalog-controller.the_page_number_is_outside_the_current_results");
            emit changed();
            return;
        }
        if (number != current_page_number) {
            query({}, static_cast<std::uint32_t>(number));
        }
    }
    void CatalogController::setPageSize(int size) {
        const auto limit = static_cast<std::uint32_t>(std::clamp(size, 1, 500));
        if (this->filter.limit == limit) {
            return;
        }
        this->filter.limit = limit;
        if (current_installation && (!auto_refresh_pending || is_querying)) {
            query();
        }
    }
    void CatalogController::cancelQuery() {
        pending_locate.clear();
        if (!is_querying && !page_refresh_pending) {
            return;
        }
        auto_refresh_pending = false;
        view_paused = true;
        reset_page_refresh();
        query_task.cancel();
        count_task.cancel();
        is_counting = false;
        count_error_text.clear();
        ++query_epoch;
        is_querying = false;
        load_cancelled = true;
        query_error_text.clear();
        status_text = qcodex::desktop::ui_message(
            "message.catalog-controller.catalog_query_cancelled_existing_assets_remain_available");
        emit changed();
    }
    void CatalogController::reloadNames() {
        if (closing) {
            return;
        }
        media_workspace.refreshNames();
        audio_controller.refreshNames();
        animation_controller.refreshNames();
        emit mediaNamesChanged();
        if (!current_installation) {
            return;
        }
        invalidate_page();
    }
    void CatalogController::reset_page_refresh() {
        page_refresh_timer.stop();
        page_refresh_pending = page_refresh_names = page_refresh_immediate = false;
        retry_page.reset();
    }
    void CatalogController::invalidate_page(bool sources_changed, bool refresh_names, bool immediate) {
        if (sources_changed) {
            ++source_status_revision;
        }
        if (closing || view_paused || !current_installation) {
            return;
        }
        page_refresh_pending = true;
        page_refresh_names |= refresh_names;
        page_refresh_immediate |= immediate;
        schedule_page_refresh();
    }
    void CatalogController::schedule_page_refresh() {
        if (!page_refresh_pending || is_querying || closing || view_paused || !current_installation) {
            return;
        }
        const auto delay = !page_refresh_immediate && query_started.isValid()
            ? int((std::max)(qint64{0}, qint64{500} - query_started.elapsed()))
            : 0;
        if (!page_refresh_timer.isActive() || page_refresh_timer.remainingTime() > delay) {
            page_refresh_timer.start(delay);
        }
    }
    void CatalogController::cancelCount() {
        if (!is_counting) {
            return;
        }
        ++count_epoch;
        count_task.cancel();
        is_counting = false;
        count_error_text = qcodex::desktop::ui_message("ui.AssetPane.count_cancelled");
        emit changed();
    }
    void CatalogController::retryCount() {
        if (!current_installation || is_querying || is_counting || matched_exact || closing) {
            return;
        }
        start_count(browser_query(), published_generation, query_epoch);
    }
    void CatalogController::start_count(catalog::CatalogQuery request, std::uint64_t generation, std::uint64_t epoch) {
        request.cursor.reset();
        request.include_summary = false;
        request.include_matching_types = false;
        request.count_only = true;
        const auto ticket = ++count_epoch;
        count_ms = 0;
        is_counting = true;
        count_error_text.clear();
        const auto task = jobs.launch(jobs::Lane::io,
            "catalog.count",
            [service = &service, installation = *current_installation, request, generation](
                jobs::TaskContext &context) -> tasks::Result<catalog::CatalogPage> {
            catalog::CatalogPage page;
            diagnostics::Failure failure;
            if (!service->locate_page(installation, request, 1, generation, page, failure, context.stop_token())) {
                return failure;
            }
            return page;
        },
            jobs::Priority::background);
        count_task = task.view();
        tasks.push_back(count_task);
        consume_gui(task, this, [this, epoch, generation, ticket](tasks::Result<catalog::CatalogPage> result) {
            if (epoch != query_epoch || generation != published_generation || ticket != count_epoch || closing) {
                return;
            }
            is_counting = false;
            if (result) {
                matched_count = result.value().matched;
                matched_exact = true;
                count_ms = result.value().query_ms;
                if (current_page_number > total_pages()) {
                    query({}, static_cast<std::uint32_t>(total_pages()), false, false);
                }
            } else {
                const auto outcome = task_failure(result.error());
                count_error_text = error_message(outcome);
                if (stale_cursor(outcome)) {
                    invalidate_page(false, false);
                }
            }
            emit changed();
        });
    }
    void CatalogController::query(
        std::optional<std::string> cursor, std::optional<std::uint32_t> number, bool automatic, bool refresh_names) {
        if (!current_installation || closing) {
            return;
        }
        if (!automatic) {
            load_cancelled = view_paused = false;
        }
        refresh_names |= page_refresh_names;
        reset_page_refresh();
        reap();
        query_task.cancel();
        count_task.cancel();
        is_counting = false;
        count_error_text.clear();
        count_ms = 0;
        const auto epoch = ++query_epoch;
        const auto installation = *current_installation;
        const auto requested_page =
            number.value_or(cursor ? (cursor == this->cursor ? current_page_number + 1
                                                             : (std::max)(std::uint32_t{1}, current_page_number - 1))
                                   : 1);
        auto request = browser_query();
        request.include_matching_types = !show_map && !assembly_mode;
        // 精确资产定位也用于没有预览器的目录条目。用户选择的筛选仍然有效。
        const bool exact_asset =
            !show_map && !assembly_mode && filter.type_ids.empty() && request.text.starts_with("asset:");
        if (exact_asset) {
            request.type_ids.clear();
        }
        const bool empty_types =
            request.type_ids.empty() && !exact_asset && (show_map || assembly_mode || !browse_native_types);
        request.cursor = std::move(cursor);
        const auto generation = published_generation;
        const auto locate = pending_locate;
        is_querying = true;
        query_is_automatic = automatic;
        query_started.start();
        query_error_text.clear();
        ++matching_count;
        const auto sources_revision = source_status_revision;
        const auto task = this->jobs.launch(jobs::Lane::io,
            "catalog.query",
            [service = &this->service,
                installation,
                request,
                number,
                generation,
                locate,
                empty_types,
                latest_generation = automatic || show_map,
                refresh_sources = sources_revision != published_source_status_revision,
                source_count = published_source_count,
                source_errors = diagnostic_rows.size()](jobs::TaskContext &context) -> tasks::Result<CatalogView> {
            context.report({"query",
                localization::message("message.catalog-controller.reading_existing_asset_catalog"),
                "assets"});
            catalog::CatalogPage page;
            if (diagnostics::Failure failure; !application::query_catalog(*service,
                    installation,
                    {request, number, generation, empty_types, latest_generation, locate},
                    page,
                    failure,
                    context.stop_token(),
                    [context](const catalog::CatalogProgress &p) {
                context.report({p.phase, p.current, "assets", p.completed, p.total});
            })) {
                return failure;
            }
            CatalogView view{std::move(page)};
            if (refresh_sources || view.page.status.sources != source_count ||
                view.page.status.source_errors != source_errors) {
                view.sources.emplace();
                diagnostics::Failure failure;
                if (!service->source_status(installation, *view.sources, failure, context.stop_token())) {
                    return failure;
                }
            }
            return view;
        },
            automatic ? jobs::Priority::background : jobs::Priority::foreground);
        query_task = task.view();
        this->tasks.push_back(query_task);
        consume_gui(task,
            this,
            [this, epoch, locate, automatic, requested_page, refresh_names, sources_revision, request](
                tasks::Result<CatalogView> result) {
            const jobs::Outcome outcome =
                result ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(result.error());
            if (epoch != query_epoch || closing) {
                return;
            }
            is_querying = false;
            if (outcome.state == jobs::State::succeeded && result) {
                auto view = std::move(result).value();
                auto page = std::move(view.page);
                if (view.sources) {
                    catalog_sources = std::move(*view.sources);
                    published_source_status_revision = sources_revision;
                    published_source_count = page.status.sources;
                }
                const auto next_names =
                    page.name_dictionary ? std::optional(page.name_dictionary->identity) : std::nullopt;
                const bool replace_page = !automatic || page.status.generation != published_generation ||
                    next_names != published_names ||
                    bool(page.name_dictionary && page.name_dictionary->ready) != names_ready ||
                    page.page_number != current_page_number;
                this->query_ms = page.query_ms;
                if (first_page_ms < 0) {
                    first_page_ms = double(first_page_timer.nsecsElapsed()) / 1e6;
                }
                if (first_assets_ms < 0 && !page.entries.empty()) {
                    first_assets_ms = double(first_page_timer.nsecsElapsed()) / 1e6;
                }
                published_names = next_names;
                names_ready = page.name_dictionary && page.name_dictionary->ready;
                published_generation = page.status.generation;
                this->cursor = std::move(page.next_cursor);
                this->previous_cursor = std::move(page.previous_cursor);
                current_page_number = page.page_number;
                matched_count = page.matched;
                this->matched_exact = page.matched_exact;
                if (!this->matched_exact) {
                    matched_count = (std::uint64_t(current_page_number) - 1) * page.page_size + page.entries.size();
                    if (!this->cursor && (!page.entries.empty() || current_page_number == 1)) {
                        this->matched_exact = true;
                    }
                }
                if (!this->matched_exact) {
                    start_count(request, published_generation, epoch);
                }
                publish_types(page.matching_types);
                if (replace_page) {
                    const auto selected_id = selected_ref ? selected_ref->asset_id : std::string{};
                    selection_row = -1;
                    for (std::size_t i = 0; i < page.entries.size(); ++i) {
                        if (selected_ref && page.entries[i].ref.asset_id == selected_id) {
                            selection_row = static_cast<int>(i);
                            if (page.entries[i].ref == *selected_ref) {
                                publish_selection(page.entries[i]);
                            }
                            break;
                        }
                    }
                    publishing = true;
                    this->model.replace(std::move(page.entries));
                }
                if (!locate.empty() && pending_locate == locate) {
                    pending_locate.clear();
                    for (int row = 0; row < this->model.rowCount(); ++row) {
                        if (this->model.entry(row)->ref.asset_id == locate) {
                            selection_row = row;
                            publish_selection(*this->model.entry(row));
                            break;
                        }
                    }
                    if (selection_row < 0) {
                        query_error_text = qcodex::desktop::ui_message(
                            "message.catalog-controller.could_not_locate_the_asset_it_is_not_in_the_current_catalog");
                    }
                }
                source_rows.clear();
                diagnostic_rows.clear();
                for (const auto &s : catalog_sources) {
                    source_rows.push_back(
                        QVariantMap{{QStringLiteral("id"), label(s.id)}, {QStringLiteral("name"), label(s.name)}});
                    if (!s.error_code.empty()) {
                        const QVariantMap diagnostic{{QStringLiteral("source"), label(s.name)},
                            {QStringLiteral("code"), label(s.error_code)},
                            {QStringLiteral("message"), ui_text(s.error_message)}};
                        diagnostic_rows.push_back(diagnostic);
                    }
                }
                const auto &s = page.status;
                is_search_ready = s.query_indexes_ready;
                total_asset_count = s.assets;
                has_catalog = s.generation || s.full_scan || s.sources;
                if (s.source_errors && refresh_error.isEmpty()) {
                    refresh_error = qcodex::desktop::ui_message(
                        "message.catalog-controller.sources_failed_to_load_view_source_diagnostics_or_reload",
                        {s.source_errors});
                }
                const auto freshness = s.freshness == "changed"
                    ? qcodex::desktop::ui_message("message.catalog-controller.sources_changed_refresh_required")
                    : this->sources_verified
                    ? qcodex::desktop::ui_message("message.catalog-controller.sources_verified")
                    : qcodex::desktop::ui_message(
                          "message.catalog-controller.cached_catalog_loaded_sources_await_verification");
                summary_text = qcodex::desktop::ui_message(
                    "message.catalog-controller.sources_assets_incomplete_parses_failures_container_objects",
                    {s.sources,
                        s.assets,
                        s.identity_pending_sources,
                        s.source_errors,
                        s.full_scan ? (s.scope == "map" ? qcodex::desktop::ui_message(
                                                              "message.catalog-controller.map_source_catalog")
                                              : s.scope == "fastfiles"
                                              ? qcodex::desktop::ui_message("message.catalog-controller.all_ff_sources")
                                              : qcodex::desktop::ui_message(
                                                    "message.catalog-controller.all_integrated_sources"))
                                    : qcodex::desktop::ui_message("message.catalog-controller.partial_source_catalog"),
                        freshness,
                        s.objects});
                if (page.name_dictionary) {
                    summary_text += page.name_dictionary->ready
                        ? qcodex::desktop::ui_message("message.catalog-controller.dictionary",
                              {dictionary_source_label(page.name_dictionary->identity.source.repository)})
                        : qcodex::desktop::ui_message("message.catalog-controller.dictionary_not_downloaded");
                }
                if (!auto_refresh_pending && !is_busy) {
                    notify_sources_ready();
                }

                emit catalogChanged();
                if (replace_page) {
                    emit pageChanged();
                }
                publishing = false;
                if (std::exchange(auto_refresh_pending, false)) {
                    const auto installation_epoch = refresh_epoch;
                    const bool background = s.assets > 0;
                    // Publish the cached page before dispatching its background update.
                    QTimer::singleShot(0, this, [this, installation_epoch, background] {
                        if (!closing && current_installation && refresh_epoch == installation_epoch) {
                            refresh({}, background);
                        }
                    });
                }
            } else if (stale_cursor(outcome)) {
                retry_page = requested_page;
                invalidate_page(false, refresh_names);
            } else if (outcome.state != jobs::State::cancelled) {
                query_error_text = error_message(outcome);
            }
            if (outcome.state != jobs::State::succeeded && !locate.empty()) {
                pending_locate.clear();
            }
            if (outcome.state == jobs::State::succeeded && refresh_names) {
                refresh_display_names();
            }
            schedule_page_refresh();
            emit changed();
        });
        emit changed();
    }

    void CatalogController::cancel_display_names() {
        names_subscription.reset();
        ++display_names_epoch;
        names_revision = names_batch = 0;
        if (display_names_observation) {
            display_names_summary.cancelled = true;
            finish_display_names();
        }
        display_names_summary = {};
        is_updating_display_names = display_names_paused = false;
        display_names_error_text.clear();
        last_display_names_run.clear();
    }
    void CatalogController::finish_display_names() {
        if (!display_names_observation) {
            return;
        }
        const auto &report = display_names_summary;
        auto detail = qcodex::desktop::ui_message("message.display-names.completed_name_targets",
            {report.read, report.reused, report.unavailable, report.failed});
        if (report.cancelled) {
            detail += qcodex::desktop::ui_message("message.catalog-controller.remaining_name_targets_cancelled");
        }
        if (!report.error.empty()) {
            detail += QStringLiteral(" · ") + ui_text(report.error);
        } else if (!report.diagnostic.empty()) {
            detail += QStringLiteral(" · ") + label(report.diagnostic);
        }
        const auto state = report.cancelled ? jobs::State::cancelled
            : report.failed || report.source_failures || !report.error.empty() || !display_names_error_text.isEmpty()
            ? jobs::State::failed
            : jobs::State::succeeded;
        std::optional<diagnostics::Failure> failure;
        if (state == jobs::State::failed) {
            // 逐目标读取或需求查询已记录真实诊断；此处只交付显示汇总。
            failure =
                diagnostics::Failure{"display_names_failed", detail.value(), diagnostics::FailureKind::error, {}, true};
        }
        complete_notification(display_names_observation, {state, std::move(failure)}, detail);
        display_names_observation.reset();
    }
    void CatalogController::retryDisplayNames() {
        if (closing || !current_installation) {
            return;
        }
        load_cancelled = view_paused = false;
        display_names_paused = false;
        display_names_error_text.clear();
        refresh_display_names();
        std::vector<asset::DisplayNameTarget> targets;
        for (int row = 0; row < this->model.rowCount(); ++row) {
            targets.push_back({this->model.entry(row)->ref});
        }
        this->loading.request_names(names_subscription.id(), std::move(targets), true);
    }
    void CatalogController::refresh_display_names() {
        if ((!show_map && !assembly_mode) || closing || load_cancelled || display_names_paused ||
            !current_installation) {
            return;
        }
        bool available_value;
        if (diagnostics::Failure available_failure; !this->service.display_names_available(
                *current_installation, assembly_mode ? "assembly" : "map", available_value, available_failure)) {
            display_names_error_text = task_error(available_failure);
            emit changed();
            return;
        }
        if (!available_value) {
            return;
        }
        if (!names_subscription.id()) {
            application::NameDemand demand;
            demand.domain = assembly_mode ? "assembly" : "map";
            demand.complete_domain = assembly_mode;
            if (assembly_mode) {
                demand.types = assembly_characters;
                demand.types.insert(demand.types.end(), assembly_weapons.begin(), assembly_weapons.end());
                if (demand.types.empty()) {
                    return;
                }
            }
            const auto epoch = display_names_epoch;
            const QPointer<CatalogController> guard(this);
            names_subscription = this->loading.subscribe_names(
                std::move(demand), [guard, epoch](const application::NameSnapshot &snapshot) {
                if (guard) {
                    QMetaObject::invokeMethod(guard, [guard, epoch, snapshot] {
                        if (guard && guard->display_names_epoch == epoch) {
                            guard->apply_names(snapshot);
                        }
                    }, Qt::QueuedConnection);
                }
            });
        }
        std::vector<asset::DisplayNameTarget> targets;
        for (int row = 0; row < this->model.rowCount(); ++row) {
            targets.push_back({this->model.entry(row)->ref});
        }
        this->loading.request_names(names_subscription.id(), std::move(targets));
    }
    void CatalogController::apply_names(const application::NameSnapshot &snapshot) {
        if (closing || snapshot.revision <= names_revision) {
            return;
        }
        names_revision = snapshot.revision;
        if (names_batch != snapshot.batch) {
            finish_display_names();
            names_batch = snapshot.batch;
            display_names_summary = {};
            display_names_error_text.clear();
        }
        is_updating_display_names = snapshot.active;
        if (snapshot.active) {
            display_names_paused = false;
        }
        display_names_summary = snapshot.result;
        const auto &report = snapshot.result;
        QStringList active_sources;
        for (const auto &value : snapshot.active_sources) {
            active_sources.push_back(label(value));
        }
        last_display_names_run = {{"producer", qulonglong(snapshot.producer)},
            {"batch", qulonglong(snapshot.batch)},
            {"read", qulonglong(report.read)},
            {"reused", qulonglong(report.reused)},
            {"failed", qulonglong(report.failed)},
            {"sourceFailures", qulonglong(report.source_failures)},
            {"unavailable", qulonglong(report.unavailable)},
            {"totalMs", report.total_ms},
            {"checkMs", report.check_ms},
            {"readWorkMs", report.read_ms},
            {"publishWorkMs", report.publish_ms},
            {"waitWorkMs", report.wait_ms},
            {"phase", label(snapshot.progress.phase)},
            {"current", label(snapshot.progress.current)},
            {"activeSources", active_sources},
            {"completed", qulonglong(snapshot.progress.completed)},
            {"total",
                snapshot.progress.total ? QVariant::fromValue(qulonglong(*snapshot.progress.total)) : QVariant{}}};
        const auto &progress = snapshot.progress;
        if (snapshot.active && (progress.phase == "display_names_read" || progress.phase == "display_names_publish") &&
            !display_names_observation) {
            display_names_observation = application::Notification::CreateProgress((assembly_mode
                    ? qcodex::desktop::ui_message("message.catalog-controller.load_chinese_and_english_assembly_names")
                    : qcodex::desktop::ui_message("message.catalog-controller.read_chinese_map_names"))
                    .value());
            bind_notification_cancel(display_names_observation, [this] {
                display_names_paused = true;
                this->loading.pause_names(names_subscription.id());
            });
        }
        if (snapshot.active && display_names_observation) {
            auto detail = qcodex::localization::message(progress.phase == "display_names_publish"
                    ? "message.catalog-controller.publishing_catalog"
                    : progress.phase == "display_names_read"
                    ? "message.catalog-controller.reading_in_file_names"
                    : "message.catalog-controller.verify_cached_names_and_fill_in_local_chinese_and_english_text");
            if (!progress.current.empty()) {
                detail += " · " + progress.current;
            }
            display_names_observation->SetStage(std::move(detail),
                progress.total ? std::optional(std::pair{progress.completed, *progress.total}) : std::nullopt);
        }
        if (snapshot.active && progress.published_entries) {
            media_workspace.refreshNames();
            emit mediaNamesChanged();
            invalidate_page(false, false);
        }
        if (!snapshot.active) {
            if (!report.error.empty()) {
                display_names_error_text = ui_text(report.error);
            } else if (snapshot.outcome.state == jobs::State::failed) {
                display_names_error_text = error_message(snapshot.outcome);
            }
            if (report.cancelled) {
                display_names_paused = true;
            }
            finish_display_names();
            if (report.changed) {
                media_workspace.refreshNames();
                emit mediaNamesChanged();
                invalidate_page(false, false);
            }
        }
        emit changed();
    }
    void CatalogController::publish_selection(const catalog::CatalogEntry &entry) {
        const auto *e = &entry;
        parameters.set_origin(current_installation, e->ref);
        selected_ref = e->ref;
        selected_index = {{QStringLiteral("name"), label(asset::display_name(e->name))},
            {QStringLiteral("type"), this->model.type_label(*e)},
            {QStringLiteral("source"), label(e->source_name)},
            {QStringLiteral("nativeKey"), e->ref.native_key ? label(*e->ref.native_key) : QString{}},
            {QStringLiteral("ordinal"), QString::number(e->ref.ordinal)},
            {QStringLiteral("generation"), QString::number(e->ref.source_generation)},
            {QStringLiteral("objectKey"), e->ref.object_key ? label(*e->ref.object_key) : QString{}},
            {QStringLiteral("state"), label(e->state)},
            {QStringLiteral("nameAmbiguous"), e->name_ambiguous},
            {QStringLiteral("recordAvailable"), e->record_available},
            {QStringLiteral("textAvailable"), e->text_available},
            {QStringLiteral("imageAvailable"), e->image_available},
            {QStringLiteral("modelAvailable"), e->model_available},
            {QStringLiteral("sceneAvailable"), e->scene_available},
            {QStringLiteral("materialAvailable"), e->material_available},
            {QStringLiteral("assetId"), label(e->ref.asset_id)}};
        selected_index.insert(QStringLiteral("audioAvailable"),
            current_installation && e->state == "identified" &&
                this->service.audio_available(*current_installation, e->ref));
        selected_index.insert(QStringLiteral("animationAvailable"),
            current_installation && e->state == "identified" &&
                this->service.animation_available(*current_installation, e->ref));
        if (e->display_names) {
            const auto &names = *e->display_names;
            selected_index.insert("internalName", label(names.internal_name));
            selected_index.insert("chineseName", names.chinese ? label(names.chinese->text) : QString{});
            selected_index.insert("englishName", names.english ? label(names.english->text) : QString{});
        }
        QVariantList evidence;
        for (const auto &n : e->name_evidence) {
            evidence.push_back(QVariantMap{{QStringLiteral("name"), label(n.name)},
                {QStringLiteral("kind"), label(std::string(asset::name_kind(n.kind)))},
                {QStringLiteral("domain"), label(n.domain)},
                {QStringLiteral("key"), label(n.logical_key)},
                {QStringLiteral("rule"), label(n.rule)},
                {QStringLiteral("inputSha256"), label(n.input_sha256)}});
        }
        selected_index.insert(QStringLiteral("nameEvidence"), evidence);
    }
    void CatalogController::exportSelection() {
        if (closing || !current_installation || !selected_ref) {
            return;
        }
        exporting::Scope scope;
        scope.kind = exporting::ScopeKind::references;
        scope.references = {*selected_ref};
        export_controller.open(*current_installation,
            std::move(scope),
            qcodex::desktop::ui_message("message.catalog-controller.selected_asset"));
    }
    void CatalogController::exportChecked() {
        if (closing || !current_installation || this->model.checked_ids().empty()) {
            return;
        }
        exporting::Scope scope;
        scope.kind = exporting::ScopeKind::assets;
        scope.assets.assign(this->model.checked_ids().begin(), this->model.checked_ids().end());
        export_controller.open(*current_installation,
            std::move(scope),
            qcodex::desktop::ui_message("message.catalog-controller.checked_assets"));
    }
    void CatalogController::exportQuery() {
        if (closing || !current_installation || is_querying) {
            return;
        }
        exporting::Scope scope;
        scope.kind = exporting::ScopeKind::filter;
        scope.query = browser_query();
        if (scope.query.type_ids.empty() && (show_map || assembly_mode || !browse_native_types)) {
            navigation_failed(qcodex::desktop::ui_message(
                "message.catalog-controller.the_current_query_has_no_supported_asset_types"));
            return;
        }
        scope.query.cursor.reset();
        scope.generation = published_generation;
        export_controller.open(*current_installation,
            std::move(scope),
            qcodex::desktop::ui_message("message.catalog-controller.current_query"));
    }
    void CatalogController::preview_reference_entry(const catalog::CatalogEntry &entry) {
        if (closing || !current_installation || entry.ref.identity != current_installation->identity) {
            return;
        }
        clear_selection();
        for (int row = 0; row < this->model.rowCount(); ++row) {
            if (this->model.entry(row)->ref == entry.ref) {
                selection_row = row;
                break;
            }
        }
        publish_selection(entry);
        emit pageChanged();
        emit changed();
        if (parameters.available()) {
            readConfiguredPreview();
        } else if (entry.text_available) {
            readText();
        } else {
            if (selection_row < 0) {
                locate_asset(label(entry.ref.asset_id));
            }
            navigation_failed(qcodex::desktop::ui_message(
                "message.catalog-controller.no_preview_is_available_for_the_referenced_asset"));
        }
    }
    void CatalogController::showReferences() {
        if (!closing && current_installation && selected_ref) {
            reference_controller.open(*selected_ref);
        }
    }
    void CatalogController::select(int row) {
        if (publishing || is_querying || row < 0) {
            return;
        }
        const auto *entry = this->model.entry(row);
        if (!entry) {
            return;
        }
        if (selected_ref && *selected_ref == entry->ref) {
            selection_row = row;
            emit changed();
            return;
        }
        clear_selection();
        selection_row = row;
        publish_selection(*entry);
        emit changed();
    }
    void CatalogController::selectRows(int row, int anchor, int modifiers, bool context) {
        if (closing || publishing || is_querying || !this->model.entry(row)) {
            return;
        }
        this->model.select_rows(
            row, anchor, (modifiers & Qt::ShiftModifier) != 0, (modifiers & Qt::ControlModifier) != 0, context);
        if (this->model.checked_ids().empty()) {
            clear_selection();
            emit changed();
        } else {
            select(row);
        }
    }
    void CatalogController::cancelText() {
        if (!is_reading) {
            return;
        }
        if (text_observation) {
            text_observation->RequestCancel();
        }
        ++text_epoch;
        text_task.cancel();
        cancel_records();
        is_reading = false;
        text_error_text = qcodex::desktop::ui_message("message.catalog-controller.content_reading_cancelled");
        emit changed();
    }
    template<class T>
    std::shared_ptr<const CatalogController::TextPreview> CatalogController::prepare_text(
        std::shared_ptr<const T> source, QString value) const {
        auto view = std::make_shared<TextPreview>();
        view->lease = source->lease;
        view->source = std::move(source);
        view->value = std::move(value);
        return view;
    }
    void CatalogController::open_media(MediaDocument::Kind kind, int max_edge, bool fields, bool shaders) {
        if (closing || !current_installation || !selected_ref) {
            return;
        }
        const auto key = kind == MediaDocument::Kind::model ? "modelAvailable"
            : kind == MediaDocument::Kind::map              ? "sceneAvailable"
            : kind == MediaDocument::Kind::image            ? "imageAvailable"
            : kind == MediaDocument::Kind::shape            ? "recordAvailable"
                                                            : "materialAvailable";
        if (kind != MediaDocument::Kind::map && !selected_index.value(QString::fromLatin1(key)).toBool()) {
            return;
        }
        const auto factory = kind == MediaDocument::Kind::model ? "builtin.preview.model"
            : kind == MediaDocument::Kind::map                  ? "builtin.preview.scene"
            : kind == MediaDocument::Kind::image                ? "builtin.preview.image"
            : kind == MediaDocument::Kind::shape                ? parameters.previewer_id()
                                                                : "builtin.preview.material";
        media_workspace.document(kind).open(*current_installation,
            *selected_ref,
            selected_index,
            parameters.configuration(factory),
            max_edge,
            fields,
            shaders,
            kind == MediaDocument::Kind::shape ? std::string_view(factory) : std::string_view{});
    }
    void CatalogController::readMaterial(bool shaders) {
        open_media(MediaDocument::Kind::material, 0, true, shaders);
    }
    void CatalogController::readMaterialPreview(int edge) {
        open_media(MediaDocument::Kind::material, edge);
    }
    void CatalogController::readAudio() {
        if (current_installation && selected_ref && selected_index.value(QStringLiteral("audioAvailable")).toBool()) {
            audio_controller.open(*current_installation,
                *selected_ref,
                selected_index.value(QStringLiteral("name")).toString(),
                false,
                parameters.configuration("builtin.preview.audio"));
        }
    }
    void CatalogController::readAnimation() {
        if (current_installation && selected_ref &&
            selected_index.value(QStringLiteral("animationAvailable")).toBool()) {
            animation_controller.open(*current_installation,
                *selected_ref,
                selected_index.value(QStringLiteral("name")).toString(),
                false,
                parameters.configuration("builtin.preview.animation"));
        }
    }
    void CatalogController::readText() {
        if (!current_installation || !selected_ref || is_reading ||
            !selected_index.value(QStringLiteral("textAvailable")).toBool()) {
            return;
        }
        emit contentRequested();
        reap();
        const auto epoch = ++text_epoch;
        const auto installation = *current_installation;
        const auto ref = *selected_ref;
        auto result = std::make_shared<std::shared_ptr<const TextPreview>>();
        is_reading = true;
        text_error_text.clear();
        auto observation = application::Notification::CreateProgress(
            (qcodex::desktop::ui_message(
                 "message.catalog-controller.read_text", {label(ref.native_key.value_or(ref.asset_id))}))
                .value());
        text_observation = observation;
        qcodex::jobs::TaskHandle admitted_value;
        diagnostics::Failure admitted_failure;
        const bool admitted = this->jobs.launch(jobs::Lane::io,
            [this, result, installation, ref, observation](std::stop_token stop) -> tasks::Result<void> {
            observation->SetStage(localization::message("message.catalog-controller.reading_text"));
            asset::SourceText data;
            if (diagnostics::Failure data_failure; !this->service.text(installation, ref, data, data_failure, stop)) {
                return data_failure;
            }
            auto source = std::make_shared<const asset::SourceText>(std::move(data));
            const auto &entry = source->entry;
            if (entry.decode_error) {
                return diagnostics::Failure{entry.decode_error->code, entry.decode_error->message};
            }
            if (!entry.text) {
                return diagnostics::Failure{"operation_failed",
                    entry.raw ? localization::message("message.catalog-controller.this_record_has_no_displayable_text")
                              : localization::message(
                                    "message.catalog-controller.this_record_has_a_null_native_text_pointer")};
            }
            preview::TextWindow window;
            window.text = *entry.text;
            window.encoding = "utf-8";
            window.total_bytes = window.text.size();
            qcodex::preview::WindowPreviewer factory;
            if (diagnostics::Failure factory_failure;
                !preview::WindowPreviewer::open("builtin.preview.text", factory, factory_failure)) {
                return factory_failure;
            }
            qcodex::preview::TextPresentation presentation;
            if (diagnostics::Failure presentation_failure;
                !factory.prepare(window, presentation, presentation_failure)) {
                return presentation_failure;
            }
            auto prepared = prepare_text(std::move(source), label(presentation.body));
            if ((stop).stop_requested()) {
                return diagnostics::cancellation_failure();
            }

            *result = std::move(prepared);
            return {};
        },
            admitted_value,
            admitted_failure,
            [this, result, epoch, observation, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
            dispatch([this, result, epoch, observation, outcome] {
                auto terminal = outcome;
                if (epoch == text_epoch) {
                    is_reading = false;
                    if (outcome.state == jobs::State::succeeded && *result) {
                        diagnostics::Failure verified_failure;
                        const bool verified = (*result)->lease->verify(verified_failure);
                        if (verified) {
                            text_preview = std::move(*result);
                            is_text_loaded = true;
                        } else {
                            terminal = {jobs::State::failed, verified_failure};
                            text_error_text = ui_text(verified_failure.message);
                        }
                    } else if (outcome.state != jobs::State::cancelled) {
                        text_error_text = error_message(outcome);
                    }
                }
                finish_read(observation, terminal, epoch == text_epoch, text_error_text);
                result->reset();
                emit changed();
            }, [](diagnostics::Failure) {
            });
        });
        if (admitted) {
            text_task = std::move(admitted_value);
            this->tasks.push_back(text_task);
            observe_job(observation, text_task);
            bind_notification_cancel(observation, [this, epoch, task = text_task] {
                task.cancel();
                if (epoch == text_epoch) {
                    cancelText();
                }
            });
        } else {
            is_reading = false;
            text_error_text = ui_text(admitted_failure.message);
            complete_notification(observation, {jobs::State::failed, admitted_failure}, text_error_text);
        }
        emit changed();
    }
    void CatalogController::readModel(int lod, int edge) {
        if (lod < 0) {
            return;
        }
        if (parameters.previewer_id() == "builtin.preview.model") {
            parameters.setText(QStringLiteral("lod"), QString::number(lod));
        }
        open_media(MediaDocument::Kind::model, edge);
    }
    void CatalogController::readScene(int edge) {
        open_media(MediaDocument::Kind::map, edge);
    }
    void CatalogController::readImage(int mip, int edge) {
        if (parameters.previewer_id() == "builtin.preview.image") {
            parameters.setText(QStringLiteral("mip"), mip < 0 ? QString{} : QString::number(mip));
        }
        open_media(MediaDocument::Kind::image, edge);
    }
} // namespace qcodex::desktop
