#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/asset/names.hpp>
#include <map>

namespace qcodex::catalog {
    /**
     * @brief 单来源的索引状态、代次、覆盖与真实失败原因。
     */
    struct CatalogSource {
        std::string id, name, state, error_code;
        localization::Text error_message;
        std::filesystem::path path;
        std::uint64_t generation = 0, declared = 0, walked = 0;
        std::optional<std::string> observation_key;
        std::uint64_t objects = 0;
    };

    /**
     * @brief 目录整体代次、覆盖和新鲜度，不把查询索引就绪当成来源全量完整。
     */
    struct CatalogStatus {
        std::string catalog_id;
        /// @note 全量扫描及完整性只覆盖当前适配器声明的发现范围。
        std::string scope;
        std::uint64_t generation = 0, sources = 0, assets = 0, source_errors = 0, identity_pending_sources = 0;
        bool full_scan = false, complete = false, query_indexes_ready = true;
        std::string freshness = "unverified";
        std::uint64_t objects = 0;
    };

    /** @brief 一个原生成员的实际读取候选及逻辑分片；多个候选保持歧义，不按遍历顺序选择。 */
    struct CatalogLocation {
        std::filesystem::path path;
        std::uint64_t offset = 0, stored_size = 0, logical_offset = 0, logical_size = 0;
        std::string content_token, metadata, native_key, type_id;
    };

    /** @brief 资产完整引用、显示和独立内容能力；名称变化不改 ref。 */
    struct CatalogEntry {
        asset::AssetRef ref;
        std::string name, type_name, source_name, state;
        bool record_available = false;
        bool text_available = false;
        bool image_available = false;
        bool model_available = false;
        bool scene_available = false;
        bool material_available = false;
        bool name_ambiguous = false;
        std::vector<asset::NameEvidence> name_evidence;
        std::optional<asset::NormalizedNameKey> normalized_name_key;
        std::optional<names::Name> shared_name;
        std::optional<asset::DisplayNames> display_names;
        std::optional<std::string> name_input_sha256;
        std::vector<CatalogLocation> locations, unit_locations;
        std::optional<std::uint64_t> unit_ordinal;
    };

    /**
     * @brief 按原始名称键的域、值与位宽进行筛选。
     */
    struct NameKeyFilter {
        std::string domain, key;
        std::uint16_t bit_width = 0;
    };

    /**
     * @brief 目录分页查询条件；cursor 由目录代次与查询约束解释。
     */
    struct CatalogQuery {
        std::string text, source_id;
        std::optional<std::string> unit_key;
        /// @brief 完整原生键的精确查询，独立于显示名称和名称哈希。
        std::optional<std::string> native_key;
        /// @brief 在已绑定的物理目录内包含子目录。
        bool include_source_subdirectories = false;
        std::vector<std::string> type_ids;
        std::uint32_t limit = 100;
        std::optional<std::string> cursor;
        std::optional<NameKeyFilter> name_key;
        std::filesystem::path source_directory;
        /// @brief 明确选择的物理来源；空集合表示不限，筛选在 Repository 查询层执行。
        std::vector<std::filesystem::path> source_paths;
        /// @brief 补齐未覆盖来源时排除本次已规划的来源。
        std::vector<std::filesystem::path> excluded_source_paths;
        std::string domain;
        /// @brief 显式请求目录状态和全局类型摘要；内部引用查询只需匹配数、条目与游标。
        bool include_summary = false;
        /// @brief 后台精确统计仅返回匹配数；不读取资产详情。
        bool count_only = false;
        /// @brief 返回名称及来源约束下的类型匹配数，独立于 type_ids 和分页窗口。
        bool include_matching_types = false;
        /// @brief 仅填充条目的完整 AssetRef；筛选及游标与普通查询一致，匹配数由分页推导。
        /// @note count_only 仍返回精确匹配数。
        bool references_only = false;
    };

    /**
     * @brief 同一冻结查询视图的资产页、目录摘要和前后游标；来源状态列表独立请求。
     */
    struct CatalogPage {
        /// @brief 视图代次和目录身份始终有效；其余全局状态与 types 仅在 include_summary 时填充。
        CatalogStatus status;
        std::vector<CatalogEntry> entries;
        std::vector<asset::SourceTypeCount> types;
        /// @brief 仅在 include_matching_types 时填充；declared_slots 为当前匹配数。
        std::vector<asset::SourceTypeCount> matching_types;
        std::uint64_t matched = 0;
        std::optional<std::string> next_cursor;
        std::optional<names::SnapshotState> name_dictionary;
        std::optional<std::string> previous_cursor;
        std::uint32_t page_number = 1, page_size = 100;
        bool matched_exact = true;
        double query_ms = 0;
    };

    /**
     * @brief 来源列表的文本筛选与数量上限。
     */
    struct CatalogSourceQuery {
        std::string text;
        std::uint32_t limit = 100;
    };

    /**
     * @brief 来源文件或对象的引用、显示信息和资产计数。
     */
    struct CatalogSourceEntry {
        asset::SourceRef source;
        std::optional<asset::SourceObject> object;
        std::string physical_name, state;
        std::uint64_t assets = 0;
    };

    /**
     * @brief 带目录状态的来源列表结果。
     */
    struct CatalogSources {
        CatalogStatus status;
        std::vector<CatalogSourceEntry> entries;
    };

    /**
     * @brief 面向提供方的冻结目录查询与引用解析合同，不暴露数据库私有访问。
     * @note 由请求借用的固定目录代次与名称视图；提供方解释各自身份规则。实现由 ReadSession 持有，调用期间须保持存活。
     */
    class IReferences {
    public:
        virtual ~IReferences() = default;

        /** @brief 返回本冻结目录及查询范围的进程内复用身份；不保留调用方借用。 */
        virtual bool reference_revision(std::string &, diagnostics::Failure &) const = 0;

        virtual bool query(CatalogPage &, diagnostics::Failure &, const CatalogQuery &) const = 0;

        virtual bool asset(std::string_view id, CatalogEntry &, diagnostics::Failure &) const = 0;
    };

    /**
     * @brief 刷新阶段、完成计数及已发布域的进度，不代表事务回滚能力。
     */
    struct CatalogProgress {
        std::string phase, current;
        std::uint64_t completed = 0;
        /// @brief 当前阶段的整体总量；nullopt 表示尚未确定，0 表示已知空阶段。
        std::optional<std::uint64_t> total;
        std::uint64_t published_entries = 0;
        std::vector<std::string> published_domains;
        bool directory_ready = false;
        std::optional<asset::DisplayNameCounts> display_counts;
    };

    using CatalogProgressSink = std::function<void(const CatalogProgress &)>;
    /**
     * @brief 某个来源路径的实际索引失败。
     */
    struct CatalogFailure {
        std::filesystem::path path;
        /// @brief 保留原始诊断（含错误种类与 system_error），呈现层按既有输出格式投影。
        diagnostics::Failure failure;
    };
    /** @brief 明确区分全部来源、指定来源与无需处理；指定空列表不会扩大为全部。 */
    enum class SourceScope {
        all,
        selected,
        none
    };
    /** @brief 一次操作的来源范围；paths 仅在 selected 时有效。 */
    struct SourceSelection {
        SourceScope scope = SourceScope::all;
        std::vector<std::filesystem::path> paths;
    };

    /** @brief 已执行名称目标的实际结果；failure 与成功互斥，unavailable 是成功中无中英文译名的子集。 */
    struct DisplayNameOutcome {
        std::optional<asset::DataDiagnostic> failure;
        bool unavailable = false;
        /// @brief 来源组调用失败的本次工作身份；逐目标投影按此去重，不另加到 failed。
        std::optional<std::string> failed_source_batch;
    };
    using DisplayNameOutcomes = std::map<std::string, DisplayNameOutcome>;
    /** @brief 一次加载的名称覆盖及实际待处理目标；revision 固定目录、词库、读取版本和文本编码。
     * @note 仅在同一修订复用；局部加载的计划不代表整个域已覆盖，取消不抹去已提交目标。
     */
    struct DisplayNamePlan {
        std::string revision;
        std::vector<std::string> types, domains;
        std::vector<asset::DisplayNameTarget> targets;
        /// @brief 实际结算结果按目标身份保存；完整 AssetRef 仅由 targets 保存一份。
        DisplayNameOutcomes outcomes;
        std::vector<std::filesystem::path> source_paths;
        /// @brief 全范围已核对持久成功标记；targets 仅含本次物化目标，其余名称由读取视图提供。
        bool full_scope = false;
    };

    /** @brief 本次请求定义处理的结算；unavailable 保留未支持或缺输入，不冒充内容读取成功。 */
    struct BusinessIndexStatus {
        std::uint64_t requested = 0, processed = 0, reused = 0, unavailable = 0, failed = 0;
        bool ready = false, cancelled = false;
        bool definitions_requested = false;
        std::uint64_t names_read = 0, names_reused = 0, names_failed = 0;
    };

    /** @brief 刷新已提交成果、基础目录 / 名称 / 业务状态及实际失败的领域报告。 */
    struct CatalogRefresh {
        /// @brief 应用名称阶段使用的冻结计划；供同次加载的面板补齐需求复用，不序列化为历史。
        std::shared_ptr<const DisplayNamePlan> name_plan;
        std::optional<source::SourceContext> source;
        BusinessIndexStatus business;
        bool names_ready = false;
        double business_ms = 0;
        double composition_names_ms = 0, definitions_ms = 0;
        std::optional<double> composition_source_prepare_ms;
        /// @brief 业务来源任务累计发布和核验毫秒；与业务墙钟不可相加。
        double business_publish_ms = 0, business_verify_ms = 0;
        std::uint64_t business_source_batches = 0, business_budget_retries = 0;
        std::optional<diagnostics::Failure> failure;
        std::vector<CatalogFailure> failures;
        CatalogStatus status;
        std::uint64_t discovered = 0, indexed = 0, reused = 0, failed = 0, removed = 0;
        bool cancelled = false;
        bool changed = false, checkpoint_complete = false;
        /// @note 阶段时间为实际墙钟耗时，publish_ms 是 index_ms 内用于发布的部分。
        double total_ms = 0, prepare_ms = 0, discover_ms = 0, check_ms = 0, index_ms = 0, publish_ms = 0, commit_ms = 0,
               first_publish_ms = 0;
        /// @brief 末尾查询索引建设和名称结清耗时，单位为毫秒；query_indexes_ms 包含在 publish_ms 中。
        double query_indexes_ms = 0, names_finish_ms = 0;
        std::optional<asset::NameIndexReport> names;
        double entries_ms = 0, entry_prepare_ms = 0, entry_sql_ms = 0, objects_ms = 0, verify_ms = 0, checkpoint_ms = 0;
        double parser_work_ms = 0, queue_wait_ms = 0, writer_wait_ms = 0;
        double transport_work_ms = 0, input_hash_work_ms = 0, patch_work_ms = 0, directory_work_ms = 0;
        /// @brief 目录准备的字节工作窗口及实际准入峰值；用于在途调度，合法超大单项可独占窗口，非 CPU 总量或进程 RSS 限额。
        std::uint64_t preparation_budget = 0, preparation_peak = 0, preparations_peak = 0;
        std::uint64_t commits = 0, checkpoints = 0;
        std::uint64_t spilled_sources = 0, cache_misses = 0, cache_writes = 0;
    };

    /**
     * @brief 目录对象的来源绑定、修订及实际状态。
     */
    struct CatalogObject {
        asset::SourceObject object;
        std::string id, source_id, source_name, state, source_revision, reader_revision;
        std::filesystem::path source_path;
        std::uint64_t source_generation = 0;
    };

    /**
     * @brief 目录来源对象的文本、格式及游标筛选。
     */
    struct CatalogObjectQuery {
        std::string text, source_id, format;
        std::uint32_t limit = 100;
        std::optional<std::string> cursor;
    };

    /**
     * @brief 来源对象分页结果及其固定目录状态。
     */
    struct CatalogObjectPage {
        CatalogStatus status;
        std::vector<CatalogObject> objects;
        std::uint64_t matched = 0;
        std::optional<std::string> next_cursor;
    };
}
