#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include "preview/media_document.hpp"
#include "preview/parameters.hpp"
#include <qcodex/preview/service.hpp>
#include "asset_model.hpp"
#include "reference_controller.hpp"
#include "export/controller.hpp"
#include "image_provider.hpp"
#include "geometry_preview.hpp"
#include "material_inspector.hpp"
#include "names/file_names_controller.hpp"
#include "audio/audio_controller.hpp"
#include "animation/animation_controller.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/application/load_session.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QTimer>
#include "data_preview_model.hpp"
#include <QElapsedTimer>
#include <map>
#include <QUrl>
#include <QVariantMap>
#include <QStringList>
#include <algorithm>

namespace qcodex::desktop {
    class CatalogController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QObject *exporter READ exporter CONSTANT)
        Q_PROPERTY(int checkedCount READ checked_count NOTIFY changed)
        Q_PROPERTY(bool pageChecked READ page_checked NOTIFY changed)
        Q_PROPERTY(QObject *references READ references CONSTANT)
        Q_PROPERTY(QObject *previewParameters READ preview_parameters CONSTANT)
        Q_PROPERTY(QAbstractItemModel *assets READ assets CONSTANT)
        Q_PROPERTY(QObject *dataPreview READ data_preview_model CONSTANT)
        Q_PROPERTY(bool dataReading READ data_reading NOTIFY changed)
        Q_PROPERTY(QVariant rawAssetError READ raw_asset_error NOTIFY changed)
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool querying READ querying NOTIFY changed)
        Q_PROPERTY(bool automaticQuery READ automatic_query NOTIFY changed)
        Q_PROPERTY(qulonglong queryGeneration READ query_generation NOTIFY changed)
        Q_PROPERTY(bool reading READ reading NOTIFY changed)
        Q_PROPERTY(bool cancelRequested READ cancel_requested NOTIFY changed)
        Q_PROPERTY(double progress READ progress NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QString loadState READ load_state NOTIFY changed)
        Q_PROPERTY(QVariant loadError READ load_error NOTIFY changed)
        Q_PROPERTY(double queryMilliseconds READ query_milliseconds NOTIFY changed)
        Q_PROPERTY(double firstPageMilliseconds READ first_page_milliseconds NOTIFY changed)
        Q_PROPERTY(double firstAssetsMilliseconds READ first_assets_milliseconds NOTIFY changed)
        Q_PROPERTY(qulonglong queryCount READ query_count NOTIFY changed)
        Q_PROPERTY(QVariantMap lastRefresh READ last_refresh NOTIFY changed)
        Q_PROPERTY(bool searchReady READ search_ready NOTIFY catalogChanged)
        Q_PROPERTY(bool catalogEstablished READ catalog_established NOTIFY changed)
        Q_PROPERTY(bool backgroundUpdating READ background_updating NOTIFY changed)
        Q_PROPERTY(qulonglong totalAssets READ total_assets NOTIFY changed)
        Q_PROPERTY(QVariant queryError READ query_error NOTIFY changed)
        Q_PROPERTY(QString textValue READ text_value NOTIFY changed)
        Q_PROPERTY(bool textLoaded READ text_loaded NOTIFY changed)
        Q_PROPERTY(QVariant textError READ text_error NOTIFY changed)
        Q_PROPERTY(QObject *media READ media CONSTANT)
        Q_PROPERTY(QObject *fileNames READ file_names CONSTANT)
        Q_PROPERTY(bool displayNamesBusy READ display_names_busy NOTIFY changed)
        Q_PROPERTY(QVariant displayNamesError READ display_names_error NOTIFY changed)
        Q_PROPERTY(QVariantMap displayNamesLastRun READ display_names_last_run NOTIFY changed)
        Q_PROPERTY(QObject *audioPreview READ audio_preview CONSTANT)
        Q_PROPERTY(QObject *animationPreview READ animation_preview CONSTANT)
        Q_PROPERTY(QVariant summary READ summary NOTIFY catalogChanged)
        Q_PROPERTY(QString installationName READ installation_name NOTIFY changed)
        Q_PROPERTY(QString searchText READ search_text NOTIFY filtersChanged)
        Q_PROPERTY(bool mapMode READ map_mode NOTIFY filtersChanged)
        Q_PROPERTY(QVariantList rootRows READ root_rows NOTIFY pageChanged)
        Q_PROPERTY(QStringList filteredTypes READ filtered_types NOTIFY filtersChanged)
        Q_PROPERTY(int filteredTypeCount READ filtered_type_count NOTIFY filtersChanged)
        Q_PROPERTY(QString filteredSource READ filtered_source NOTIFY filtersChanged)
        Q_PROPERTY(QVariantMap selected READ selected NOTIFY changed)
        Q_PROPERTY(QVariantList sources READ sources NOTIFY catalogChanged)
        Q_PROPERTY(QVariantList types READ types NOTIFY typesChanged)
        Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY catalogChanged)
        Q_PROPERTY(bool hasMore READ has_more NOTIFY changed)
        Q_PROPERTY(bool hasPrevious READ has_previous NOTIFY changed)
        Q_PROPERTY(qulonglong pageNumber READ page_number NOTIFY changed)
        Q_PROPERTY(int pageSize READ page_size NOTIFY changed)
        Q_PROPERTY(qulonglong totalPages READ total_pages NOTIFY changed)
        Q_PROPERTY(bool countExact READ count_exact NOTIFY changed)
        Q_PROPERTY(bool counting READ counting NOTIFY changed)
        Q_PROPERTY(QVariant countError READ count_error NOTIFY changed)
        Q_PROPERTY(double countMilliseconds READ count_milliseconds NOTIFY changed)
        Q_PROPERTY(int selectedRow READ selected_row NOTIFY changed)
        Q_PROPERTY(qulonglong matched READ matched NOTIFY changed)
        Q_PROPERTY(int loaded READ loaded NOTIFY changed)
    public:
        CatalogController(const catalog::Service &,
            application::LoadSession &,
            const preview::Service &,
            PreviewPreferences &,
            MediaWorkspace &,
            const exporting::Service &,
            names::ImportStatusReader,
            jobs::Executor &,
            bool primary = true,
            QObject *parent = nullptr);
        ~CatalogController() override;
        const std::optional<source::SourceContext> &installation() const {
            return current_installation;
        }
        /// @brief 主资产工作区的动画播放器，由模型配置页提供当前播放模型。
        AnimationController &animation() {
            return animation_controller;
        }
        const std::optional<asset::AssetRef> &selected_reference() const {
            return selected_ref;
        }
        QString search_text() const {
            return QString::fromStdString(filter.text);
        }
        QStringList filtered_types() const {
            QStringList out;
            for (const auto &type : filter.type_ids) {
                out.push_back(QString::fromStdString(type));
            }
            return out;
        }
        /// @brief 已勾选的类型选项数，包含因当前名称没有匹配而隐藏的选项。
        int filtered_type_count() const;
        QString filtered_source() const {
            return QString::fromStdString(filter.source_id);
        }
        void choose_kind(int);
        void locate_asset(const QString &);
        bool map_mode() const {
            return show_map;
        }
        void set_assembly_types(std::vector<std::string> characters, std::vector<std::string> weapons);
        QVariantList root_rows() const;
        Q_INVOKABLE void searchAssembly(const QString &, bool characters = true, bool weapons = true);
        /** @brief 从当前内存页捕获完整引用；不查询数据库，未在当前页中找到时返回空值。 */
        Q_INVOKABLE QVariant assemblyReference(const QString &id) const;
        Q_INVOKABLE void setMapMode(bool maps);
        void cancel_navigation() {
            if (!pending_locate.empty()) {
                cancelQuery();
            }
        }
        void request_browser() {
            emit browserRequested();
        }
        void navigation_failed(UiText value) {
            query_error_text = std::move(value);
            emit changed();
        }
        /** @brief 激活来源并查询首页；已有索引的启动恢复可直接浏览持久目录和名称。 */
        void set_installation(source::SourceContext, bool reuse_index = false);
        void clear_installation();
        QObject *exporter() {
            return &export_controller;
        }
        void set_highest_texture_quality(bool enabled) {
            export_controller.set_highest_texture_quality(enabled);
        }
        int checked_count() const {
            return static_cast<int>(model.checked_ids().size());
        }
        bool page_checked() const {
            return model.page_checked();
        }
        Q_INVOKABLE void setChecked(int row, bool value) {
            model.set_checked(row, value);
        }
        Q_INVOKABLE void checkPage() {
            model.check_page();
        }
        Q_INVOKABLE void clearChecks() {
            model.clear_checks();
            clear_selection();
            emit changed();
        }
        Q_INVOKABLE void exportSelection();
        Q_INVOKABLE void exportChecked();
        Q_INVOKABLE void exportQuery();
        QObject *references() {
            return &this->reference_controller;
        }
        Q_INVOKABLE void showReferences();
        QObject *preview_parameters() {
            return &this->parameters;
        }
        QAbstractItemModel *assets() {
            return &model;
        }
        bool available() const {
            return current_installation.has_value();
        }
        bool busy() const {
            return is_busy;
        }
        bool querying() const {
            return is_querying;
        }
        /// @brief 自动刷新期间仍允许用户切页，用户查询可取消并取代该刷新。
        bool automatic_query() const {
            return is_querying && query_is_automatic;
        }
        qulonglong query_generation() const {
            return query_epoch;
        }
        bool reading() const {
            return is_reading;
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
        QString load_state() const;
        UiText load_error() const {
            return query_error_text.isEmpty() ? refresh_error : query_error_text;
        }
        double query_milliseconds() const {
            return query_ms;
        }
        double first_page_milliseconds() const {
            return first_page_ms;
        }
        double first_assets_milliseconds() const {
            return first_assets_ms;
        }
        qulonglong query_count() const {
            return matching_count;
        }
        QVariantMap last_refresh() const {
            return last_refresh_time;
        }
        bool search_ready() const {
            return is_search_ready;
        }
        bool catalog_established() const {
            return has_catalog;
        }
        bool background_updating() const {
            return is_busy && background_refresh;
        }
        qulonglong total_assets() const {
            return total_asset_count;
        }
        UiText query_error() const {
            return query_error_text;
        }
        QString text_value() const {
            return text_preview ? text_preview->value : QString{};
        }
        bool text_loaded() const {
            return is_text_loaded;
        }
        UiText text_error() const {
            return text_error_text;
        }
        QObject *media() {
            return &media_workspace;
        }
        QObject *file_names() {
            return &this->file_names_controller;
        }
        bool display_names_busy() const {
            return is_updating_display_names;
        }
        QVariantMap display_names_last_run() const {
            return last_display_names_run;
        }
        UiText display_names_error() const {
            return display_names_error_text;
        }
        QObject *audio_preview() {
            return &this->audio_controller;
        }
        QObject *animation_preview() {
            return &this->animation_controller;
        }
        UiText summary() const {
            return summary_text;
        }
        QString installation_name() const;
        QVariantMap selected() const {
            return selected_index;
        }
        QVariantList sources() const {
            return source_rows;
        }
        QVariantList types() const {
            return type_rows;
        }
        QVariantList diagnostics() const {
            return diagnostic_rows;
        }
        bool has_more() const {
            return this->cursor.has_value();
        }
        bool has_previous() const {
            return previous_cursor.has_value();
        }
        qulonglong page_number() const {
            return current_page_number;
        }
        int page_size() const {
            return static_cast<int>(filter.limit);
        }
        qulonglong total_pages() const {
            return (std::max)(std::uint64_t(1), matched_count / filter.limit + (matched_count % filter.limit != 0));
        }
        bool counting() const {
            return is_counting;
        }
        UiText count_error() const {
            return count_error_text;
        }
        double count_milliseconds() const {
            return count_ms;
        }
        Q_INVOKABLE void retryCount();
        Q_INVOKABLE void cancelCount();
        bool count_exact() const {
            return matched_exact;
        }
        int selected_row() const {
            return selection_row;
        }
        qulonglong matched() const {
            return matched_count;
        }
        int loaded() const {
            return model.rowCount();
        }
        Q_INVOKABLE void refreshAll();
        Q_INVOKABLE void refreshFiles(const QList<QUrl> &);
        Q_INVOKABLE void indexNames(bool retryFailed = false);
        Q_INVOKABLE void reloadNames();
        Q_INVOKABLE void retryDisplayNames();
        Q_INVOKABLE void cancelRefresh();
        Q_INVOKABLE void cancelLoading();
        Q_INVOKABLE void search(const QString &text, const QStringList &types = {}, const QString &source = {});
        Q_INVOKABLE void nextPage();
        Q_INVOKABLE void previousPage();
        Q_INVOKABLE void jumpPage(const QString &);
        Q_INVOKABLE void cancelQuery();
        Q_INVOKABLE void setPageSize(int);
        Q_INVOKABLE void select(int row);
        Q_INVOKABLE void selectRows(int row, int anchor, int modifiers = 0, bool context = false);
        Q_INVOKABLE void readConfiguredPreview(int maxEdge = 0);
        Q_INVOKABLE void readRecord();
        /// @brief 打开指定预览文档持有的原资产；与浏览器当前选中项独立。
        Q_INVOKABLE void openOriginalAsset(const QString &document);
        QObject *data_preview_model() {
            return &data_preview;
        }
        bool data_reading() const {
            return raw_reading;
        }
        UiText raw_asset_error() const {
            return raw_error;
        }
        Q_INVOKABLE void readText();
        Q_INVOKABLE void readAudio();
        Q_INVOKABLE void readAnimation();
        Q_INVOKABLE void readMaterial(bool shaders = false);
        Q_INVOKABLE void readMaterialPreview(int maxEdge = 0);
        Q_INVOKABLE void cancelText();
        Q_INVOKABLE void readImage(int mip = -1, int maxEdge = 0);
        Q_INVOKABLE void readModel(int lod = 0, int maxEdge = 0);
        Q_INVOKABLE void readScene(int maxEdge = 0);
        Q_INVOKABLE void cancelPending();
        Q_INVOKABLE void resumePending();
    signals:
        void browserRequested();
        void filtersChanged();
        void contentRequested();
        void dataPreviewRequested();
        void mediaNamesChanged();
        void mediaNamesSuspended();
        void changed();
        void catalogChanged();
        void typesChanged();
        /// @brief 完整刷新发现了与当前安装不同的物理成员范围。
        void catalogBindingChanged(const source::SourceContext &previous, const source::SourceContext &refreshed);
        void installationChanged();
        void pageChanged();

    private:
        void begin_record_preview(bool data);
        void preview_reference_entry(const catalog::CatalogEntry &);
        DataPreviewModel data_preview;
        void read_original_asset(const asset::AssetRef &, QString name);
        void cancel_original_asset();
        jobs::TaskHandle raw_task;
        std::uint64_t raw_epoch = 0;
        bool raw_reading = false;
        UiText raw_error;
        struct TextPreview {
            std::shared_ptr<const asset::ISourceLease> lease;
            std::shared_ptr<const void> source;
            QString value;
        };
        template<class T> std::shared_ptr<const TextPreview> prepare_text(std::shared_ptr<const T>, QString = {}) const;
        std::shared_ptr<const TextPreview> text_preview;
        void apply_scan(const application::ScanSnapshot &);
        void apply_names(const application::NameSnapshot &);
        void open_media(MediaDocument::Kind, int max_edge, bool fields = false, bool shaders = false);
        void refresh(std::vector<std::filesystem::path>, bool background = false);
        /**
         * @brief 异步读取完整资产页；自动刷新仅在结果变化时替换行，不是轻量元数据查询。
         * @note 用户请求取消旧查询；只有当前 epoch 的结果可以发布到列表。
         */
        void query(std::optional<std::string> cursor = {},
            std::optional<std::uint32_t> page = {},
            bool automatic = false,
            bool refresh_names = true);
        /// @brief 合并发布、名称与结算的列表失效；来源状态仅随实际来源变化失效。
        void invalidate_page(bool sources_changed = false, bool refresh_names = true, bool immediate = false);
        /// @brief 首批结果及时读取，其余自动查询间隔至少 500ms；结算可提前补齐，且不抢占在途查询。
        void schedule_page_refresh();
        void reset_page_refresh();
        void refresh_display_names();
        void finish_display_names();
        void cancel_display_names();
        void change_map_mode(bool);
        catalog::CatalogQuery browser_query() const;
        /// @brief 将同一查询快照的正数计数投影为筛选选项及资产列表类型标签。
        void publish_types(const std::vector<asset::SourceTypeCount> &matching);
        void publish_selection(const catalog::CatalogEntry &);
        void clear_selection();
        void reap();
        struct RecordRead {
            preview::Session session;
            std::shared_ptr<application::Notification> observation;
            std::uint64_t epoch;
            std::optional<std::uint64_t> raw_generation;
            UiText error;
            std::optional<diagnostics::Failure> failure;
            delegates::Connection events;
            jobs::Subscription terminal;
        };
        void finish_records();
        void cancel_records();
        std::vector<RecordRead> record_reads;
        const catalog::Service &service;
        application::LoadSession &loading;
        bool primary = true, scan_active_seen = false, resume_scan = false, view_paused = false;
        application::LoadSubscription scan_subscription, names_subscription;
        std::shared_ptr<application::Notification> scan_notification;
        std::uint64_t scan_revision = 0, names_revision = 0, names_batch = 0;
        std::map<std::string, std::uint64_t> domain_publications;
        QVariantMap last_display_names_run;
        QTimer page_refresh_timer;
        QElapsedTimer query_started;
        bool page_refresh_pending = false, page_refresh_names = false, page_refresh_immediate = false;
        bool first_publication_seen = false;
        bool query_is_automatic = false;
        /// @brief 游标失效时保留目标页，重试仍经自动刷新节流，用户新请求会覆盖它。
        std::optional<std::uint32_t> retry_page;
        /// @brief 来源列表独立失效，名称或分页代次改变不触发重复来源查询；空来源列表也是有效缓存。
        std::uint64_t source_status_revision = 1, published_source_status_revision = 0, published_source_count = 0;
        const preview::Service &previews;
        jobs::Executor &jobs;

        MediaWorkspace &media_workspace;

        PreviewParameters parameters;
        ExportController export_controller;
        ReferenceController reference_controller;
        AssetModel model;
        FileNamesController file_names_controller;
        AudioController audio_controller;
        AnimationController animation_controller;
        std::optional<source::SourceContext> current_installation;
        std::vector<jobs::TaskHandle> tasks;
        jobs::TaskHandle query_task, text_task, count_task;
        void start_count(catalog::CatalogQuery, std::uint64_t generation, std::uint64_t epoch);
        bool is_counting = false;
        std::uint64_t count_epoch = 0;
        UiText count_error_text;
        double count_ms = 0;
        std::uint64_t display_names_epoch = 0;
        bool is_updating_display_names = false;
        bool display_names_paused = false;
        std::shared_ptr<application::Notification> display_names_observation;
        catalog::DisplayNameRefresh display_names_summary;
        UiText display_names_error_text;
        std::shared_ptr<application::Notification> text_observation;
        std::uint64_t refresh_epoch = 0, query_epoch = 0, text_epoch = 0, published_generation = 0;
        bool is_busy = false, is_querying = false, is_reading = false, cancellation_requested = false,
             is_text_loaded = false;
        double current_progress = -1;
        UiText query_error_text, summary_text;
        UiText status_text, text_error_text;
        UiText refresh_error;
        QElapsedTimer first_page_timer;
        double query_ms = 0, first_page_ms = -1, first_assets_ms = -1;
        std::uint64_t matching_count = 0;
        QVariantMap last_refresh_time;
        std::vector<catalog::CatalogSource> catalog_sources;
        bool sources_verified = false, is_search_ready = true;
        std::optional<asset::NameIndexReport> indexed_names;
        void notify_sources_ready();
        bool auto_refresh_pending = false, has_catalog = false, background_refresh = false, load_cancelled = false;
        std::uint64_t total_asset_count = 0;
        std::string pending_locate;
        QVariantMap selected_index;
        QVariantList source_rows, type_rows, diagnostic_rows;
        std::optional<asset::AssetRef> selected_ref;
        catalog::CatalogQuery filter;
        std::string other_search_text;
        bool show_map = false;
        bool assembly_mode = false;
        bool browse_native_types = false;
        std::vector<std::string> assembly_characters, assembly_weapons;
        struct AssetTypeGroup {
            std::string id;
            UiText name;
            std::vector<std::string> types;
        };
        std::vector<AssetTypeGroup> asset_type_groups;
        std::optional<std::string> cursor;
        std::optional<std::string> previous_cursor;
        std::uint32_t current_page_number = 1;
        int selection_row = -1;
        bool matched_exact = true, publishing = false, closing = false;
        std::uint64_t matched_count = 0;
        std::optional<names::Identity> published_names;
        bool names_ready = false;
    };
}
