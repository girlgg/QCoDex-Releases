#pragma once
#include <qcodex/application/notification.hpp>
#include <qcodex/desktop/entry.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/service.hpp>
#include "folder_dialog.hpp"
#include "asset_type_filters.hpp"
#include "widgets.hpp"
#include <qcodex/application/catalog.hpp>
#include <qcodex/application/catalog_loading.hpp>
#include <qcodex/composition/roster_cache.hpp>
#include <qcodex/application/sources.hpp>
#include <qcodex/source/library.hpp>
#include <qcodex/export/contracts.hpp>
#include <atomic>
#include <map>
#include <span>
#include <set>
#include <vector>

namespace qcodex::desktop {
    class AssemblyPane;

    /** @brief 从已登记游戏打开资产预览。面板显隐只影响绘制，异步会话由控制器持有。 */
    class CatalogPane final {
    public:
        /// @brief 分类共享活动来源，各自保存搜索、分页和选择。
        enum class View {
            assets,
            assembly,
            maps,
            particles,
            ui,
            count
        };
        using OpenPreview =
            std::function<bool(const source::SourceContext &, preview::Request, std::string, diagnostics::Failure &)>;

        using Export = std::function<void(source::SourceContext, exporting::Scope)>;
        using BindExport = std::function<bool(const asset::AssetRef &, diagnostics::Failure &)>;
        using AssetAction = std::function<void(const source::Registration &, const catalog::CatalogEntry &)>;

        CatalogPane(
            const Services &, AssemblyPane &, OpenPreview, Export, BindExport, AssetAction, std::string language);
        /// @brief 绘制当前分类，目录结果及浏览状态独立于窗口停靠位置。
        void draw(View);
        /// @brief 分类切换使当前搜索框失焦，提交尚未应用的文字。
        void commit_search(View);
        /// @brief 绘制设置中的来源列表，和资产浏览器共享同一登记快照、活动来源及后台操作。
        void draw_library();
        void set_language(std::string);
        void poll();
        /// @brief 桌面确认退出后停止来源、目录和名称请求，保留被借用的会话直到结算。
        void request_shutdown();
        /// @brief 检查目录相关的后台任务是否已全部结算。
        bool idle() const;
        /// @brief 从选中目录同步解析资产及其显式依赖，再提交完整的预览请求。
        bool open_id(std::string_view asset,
            diagnostics::Failure &,
            std::optional<std::uint32_t> max_edge = {},
            std::span<const std::string> dependencies = {});
        /// @brief 通过完整引用打开资源；文档可传入原安装上下文以独立于浏览器选择。
        bool open_ref(const asset::AssetRef &,
            diagnostics::Failure &,
            const source::SourceContext * = nullptr,
            bool original = false);
        bool asset(std::string_view id, catalog::CatalogEntry &, diagnostics::Failure &) const;
        bool search(std::string_view source,
            std::string_view text,
            std::optional<std::vector<std::string>> types,
            diagnostics::Failure &);
        const catalog::CatalogPage &last_page() const {
            return views.front().page;
        }
        const diagnostics::Failure &failure() const {
            return failure(View::assets);
        }
        bool querying_assets() const {
            return busy(View::assets);
        }
        const diagnostics::Failure &failure(View) const;
        bool busy(View) const;
        /** @brief 当前已成功激活的登记，用于独立窗口偏好。 */
        const std::optional<source::Registration> &registration() const {
            return selected;
        }

    private:
        static constexpr auto view_count = static_cast<std::size_t>(View::count);

        struct Results {
            jobs::Task<catalog::CatalogPage> querying;
            std::shared_ptr<composition::BrowserPage> browser_page;
            jobs::Task<catalog::CatalogPage> counting;
            catalog::CatalogPage page;
            std::optional<catalog::CatalogQuery> pending_query, displayed_query;
            std::vector<asset::AssetRef> selection;
            std::array<char, 512> filter{};
            std::string search_text;
            std::optional<std::vector<std::string>> types;
            std::array<char, 128> type_search{};
            ui::PageEditor pager;
            std::optional<std::uint32_t> requested_page;
            /// @brief 当前查询使用的条数及最后测得的整行容量。组装页容量按根条目计算。
            std::uint32_t page_limit = 14, visible_rows = 0;
            double resize_after = 0;
            bool filter_characters = false, filter_weapons = false;
            bool scroll_to_top = true;
            diagnostics::Failure error;
            bool name_refresh = false;
            bool names_dirty = false;
        };
        /** @brief UI 分类单列表的导航栈。每层独立保存进入子目录或搜索前的位置。 */
        struct LuaFolder {
            std::string name, prefix, selected_child;
            std::uint32_t page = 1;
            float scroll = 0;
        };
        /** @brief 文件索引指向 UI 分类当前快照的 entries，文件夹不构造虚假资产。 */
        struct LuaRow {
            std::string name, key;
            std::optional<std::size_t> file;
        };
        std::vector<LuaFolder> lua_path{{}};
        std::vector<LuaRow> lua_rows;
        float lua_scroll = 0;
        std::optional<float> lua_restore;
        static bool load_lua_files(const catalog::Service &,
            const source::SourceContext &,
            catalog::CatalogQuery,
            catalog::CatalogPage &,
            diagnostics::Failure &,
            std::stop_token);
        void refresh_lua_rows(Results &, std::uint32_t page, float scroll);
        void set_lua_page(Results &, std::uint32_t page);
        void ascend_lua(Results &, std::size_t depth);
        void draw_lua_path(Results &);
        void draw_lua_rows(Results &, float height);

        /** @brief 后台合并名称提交事件，主线程只刷新已查询的页面。 */
        struct NameDelivery {
            std::mutex mutex;
            bool dictionary_changed = false;
            std::set<std::filesystem::path> changed_sources;
        };
        /** @brief 绑定目录代次和搜索词的类型数量，不包含当前勾选条件。 */
        struct TypeCounts {
            std::uint64_t generation;
            std::string search;
            std::uint64_t total;
            std::map<std::string, std::uint64_t, std::less<>> by_type;
            std::uint64_t sum(std::span<const std::string>) const;
        };

        bool selection_from_discovery = false;
        void activate(std::string id, bool just_added = false);
        void change_source(application::SourceUpdate);
        void poll_source_change();
        void draw_library_card(const source::InstallationFolder &);
        void draw_library_dialogs();
        bool library_busy() const;
        void publish_selection(std::optional<source::Registration>);
        void refresh(bool fresh_discovery = false);
        /// @brief 来源变化时按当前安装增量核对，仅在同一原生发生项上重试一次。
        void open_browser_asset(const asset::AssetRef &, bool original, const catalog::CatalogEntry *entry = nullptr);
        void retry_browser_asset(const asset::AssetRef &, bool original);
        struct PendingOpen {
            asset::AssetRef reference;
            bool original;
        };
        std::optional<PendingOpen> pending_open;
        void poll_indexing();
        void finish_loading(const diagnostics::Failure & = {});
        void reset_results();
        /// @brief 在同一已发布安装上预取缺页，保留其余分类的导航、查询和选择。
        void restore_pages(bool directory_changed);
        void query(View, std::optional<std::uint32_t> page = {}, bool from_pager = false);
        void fit_page(View, std::uint32_t visible_rows);
        void count(Results &);
        void poll_count(Results &);
        void poll_names();
        const TypeCounts *matching_type_counts(const Results &) const;
        void draw_search(View, const char *hint);
        bool draw_filters(View, Results &, float width);
        void draw_asset_row(View, const catalog::CatalogEntry &, float height);
        void draw_asset_actions(View, const catalog::CatalogEntry &);
        std::string default_previewer(const catalog::CatalogEntry &) const;
        bool open_entry(const catalog::CatalogEntry &,
            diagnostics::Failure &,
            const source::SourceContext * = nullptr,
            bool original_asset = false,
            std::optional<std::uint32_t> max_edge = {},
            std::vector<asset::AssetRef> dependencies = {});
        std::string text(std::string_view) const;

        const sources::Library &library;
        cache::ICache &source_cache;
        const catalog::Service &catalog;
        const preview::Service &previews;
        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
        const application::CatalogLoading &loading;
        std::shared_ptr<NameDelivery> name_delivery = std::make_shared<NameDelivery>();
        delegates::Connection dictionary_connection;
        delegates::Connection names_connection;
        AssemblyPane &assembly;
        const std::filesystem::path preview_config;
        OpenPreview publish_preview;
        Export export_asset;
        BindExport bind_export;
        AssetAction asset_menu;
        std::string language;
        jobs::TaskScope requests;
        jobs::Task<source::Registration> selecting;
        jobs::Task<application::SourceUpdateResult> changing;
        application::SourceAction source_action = application::SourceAction::load;
        std::string source_target;
        jobs::Task<catalog::CatalogRefresh> indexing;
        /// @brief 当前加载作业已提交可查询的目录，文件名和业务名称可以继续在后台处理。
        std::shared_ptr<std::atomic_bool> index_directory_ready;
        /// @brief 补齐浏览记录可能不改变目录代次，独立记录本轮是否实际发布了关系。
        std::shared_ptr<std::atomic_bool> assembly_published;
        application::NotificationTask index_notice;
        std::map<std::string, application::CatalogLoadDurations> load_durations;
        std::shared_ptr<FolderDialog> folder;
        std::string relocate_target, dialog_source, rename_draft;
        bool open_rename = false, open_remove = false;
        source::LibrarySnapshot installed;
        std::optional<source::Registration> selected;
        std::array<Results, view_count> views;
        AssetTypeFilters asset_types;
        std::optional<TypeCounts> type_counts;
        diagnostics::Failure library_error;
    };
}
