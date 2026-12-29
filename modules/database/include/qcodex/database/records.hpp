#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/database/search_expression.hpp>
#include <qcodex/names/dictionary.hpp>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace qcodex::database {
    /** @brief 集中建索引时即将执行的数据库操作。观察者只转发进度，不得重入数据库。 */
    enum class IndexStep {
        waiting,
        type,
        name,
        native_key,
        locator,
        search_texts,
        full_text,
        commit
    };
    using IndexObserver = std::function<void(IndexStep)>;
    using Id = std::uint64_t;
    struct State;
    /**
     * @brief 数据库登记的安装根记录，Id 是库内身份。
     */
    struct Version {
        Id id = 0;
        std::filesystem::path root;
        /// @brief 目录与名称事实分别递增；引用图提交不改变分页或定义输入修订。
        std::uint64_t catalog_revision = 0, names_revision = 0;
    };
    /**
     * @brief 已观察的来源文件记录，包含相对路径、字节长度与原始高精度修改时间。
     */
    struct File {
        Id id = 0, version = 0;
        std::string relative_path;
        std::uint64_t size = 0;
        std::int64_t modified_time = 0;
    };
    /** @brief 已提交的物理来源绑定，first_dependency 是原生输入槽 1 的路径（若存在）。 */
    struct IndexedSource {
        std::filesystem::path path, first_dependency;
        std::string provider, family, format_version, adapter_revision;
        /// @brief 与主单元同一快照的读取规则与依赖完整性，额外输入由提供方重新发现。
        std::string reader_revision, layout_revision;
        bool extra_inputs = false;
    };
    /** @brief 资产自有名称证据；language 空值表示非本地化名称，origin/import_key 保留原始来源。 */
    struct AssetName {
        std::string language, name, origin = "direct", import_key;
        bool operator==(const AssetName &) const = default;
    };
    /** @brief 索引单元绑定；物理路径由所属文件和安装根恢复，嵌入对象保持独立局部键。 */
    struct IndexBinding {
        std::string provider, family, format_version, adapter_revision, reader_revision, revision, format;
        std::optional<std::string> object_key, object_revision;
        /// @brief 文件级索引读取使用的布局修订；不参与资产发生项身份。
        std::string layout_revision;
    };
    /** @brief 原生读取范围及逻辑分片事实；component 仅在准备期间表示收据输入槽。 */
    struct AssetLocation {
        std::uint32_t component = 0;
        Id file = 0;
        std::filesystem::path path;
        std::uint64_t offset = 0, stored_size = 0, logical_offset = 0, logical_size = 0;
        std::vector<std::uint8_t> content_token, metadata;
        std::string native_key, type_id;
    };
    /** @brief 提供方私有定位的编码身份；在数据库中共享声明，资产行仅关联编码编号。 */
    struct LocatorCodec {
        std::string provider, format;
        std::uint32_t version = 0;
        auto operator<=>(const LocatorCodec &) const = default;
    };
    /** @brief 派生显示名称的可重建证据；source_path 为安装内路径，诊断与文本分别保存。 */
    struct DisplayNameDetail {
        std::string language, text, key, source_path, source_revision;
        std::uint64_t ordinal = 0;
        std::string error_code, error_message;
        bool operator==(const DisplayNameDetail &) const = default;
    };
    /** @brief 数据库资产、名称与来源关系；locator 私有字节只由所属提供方解释。 */
    struct Asset {
        Id id = 0, file = 0, ordinal = 0;
        std::string type_id;
        std::optional<std::string> native_key, key_domain;
        std::optional<names::Key> name_key;
        /// @note 自描述条目 locator 的前 32 字节是公开的内容绑定身份，其余字节由生产方解释。
        std::vector<std::uint8_t> locator;
        IndexBinding binding;
        LocatorCodec codec;
        std::filesystem::path source_path, installation_root;
        std::string relative_path, type_name;
        std::vector<AssetName> names;
        std::vector<DisplayNameDetail> display_details;
        /// @brief 已发布显示名称的读取及解释修订；不参与资产来源身份。
        std::string display_reader_revision;
        std::vector<AssetLocation> locations, unit_locations;
        std::optional<std::uint64_t> unit_ordinal;
        std::optional<names::Name> dictionary_name;
        /// @brief 本次查询同组的其他根身份，不修改原始定位信息。
        std::vector<std::string> assembly_sources;
    };
    /** @brief 固定排序位置；文件路径由同一数据库视图内的 file 身份解析。 */
    struct AssetPosition {
        Id file = 0, ordinal = 0;
    };
    /** @brief 同步资产查询；position 的比较只影响行窗口，匹配计数独立于窗口。 */
    struct AssetQuery {
        Id version = 0, dictionary_source = 0;
        std::string text;
        std::vector<SearchNode> expression;
        std::vector<std::string> type_ids;
        std::optional<Id> file;
        std::optional<std::string> unit_key;
        std::optional<std::vector<Id>> ordinals;
        std::optional<std::vector<Id>> files;
        /// @brief 安装内相对路径集合，由 Repository 直接限定候选来源。
        std::optional<std::vector<std::string>> relative_paths;
        /// @brief 补齐局部名称计划时排除已覆盖的来源，与其他筛选相交。
        std::vector<std::string> excluded_relative_paths;
        std::optional<std::string> key_domain;
        std::optional<names::Key> name_key;
        std::optional<std::vector<std::uint8_t>> identity;
        /// @brief 有界批次的完整 locator 身份，空集合不匹配任何资产。
        std::optional<std::vector<std::vector<std::uint8_t>>> identities;
        std::optional<std::string> native_hash, native_key;
        /// @brief 引用预读独占的有序精确键对。仅用于无摘要、无游标的首窗口，名称键互异。
        std::vector<std::pair<std::uint64_t, std::string>> reference_keys;
        std::optional<AssetPosition> position;
        /// @brief reverse 反向取相邻行后恢复正序；summarize=false 由冻结调用方复用已有摘要。
        bool reverse = false, summarize = true;
        /// @brief 同一冻结视图的已有计数，仅用于选择稀疏类型的分页路径。
        std::optional<std::uint64_t> known_matches;
        /// @brief 仅计算完整匹配数，不读取资产详情或执行分页。
        bool count_only = false;
        /// @brief 按类型聚合完整匹配集，忽略分页位置；与 count_only 一起请求时不读取资产详情。
        bool count_by_type = false;
        /// @brief 是否加载名称和附加位置；资产行的原生定位与来源绑定始终保留。
        bool include_details = true;
        /// @brief 仅取尚未持久化组装关系的根，供目录完成后补齐。
        bool missing_roster = false;
        /// @brief 组装浏览时隐藏已核验无组装内容的根，保留未解析项。
        bool hide_empty_assemblies = false;
        /// @brief 组装浏览按当前语言显示名或内部名优先排列，空值保持原顺序。
        std::string assembly_name_language;
        /// @brief 由组装提供方声明，只有这些类型允许在来源范围内按完整原生键聚合。
        std::vector<std::string> character_types;
        /// @brief UTF-8 相对路径范围；prefix 包含末尾分隔符，directory 只匹配直接子文件。
        std::string path_prefix;
        std::optional<std::string> directory;
        /// @brief 仅显式页码定位使用；连续翻页使用 position。
        std::uint64_t offset = 0;
        std::uint32_t limit = 100;
    };
    /** @brief 有界资产页及当前查询摘要；名称只影响显示，不改写 locator。 */
    struct AssetPage {
        std::vector<Asset> assets;
        /// @brief 仅在 count_by_type 时填充，包含匹配数大于零的类型。
        std::vector<std::pair<std::string, std::uint64_t>> type_counts;
        std::uint64_t matched = 0;
        /// @brief 首屏可跳过完整计数；has_more 来自多读一行，完整计数或确定末页后 matched_exact 有效。
        bool matched_exact = true, has_more = false;
    };
    /** @brief 来源对象的原始范围；ordinal_base 存在时声明内嵌资产目录，不等同于外部载荷。 */
    struct SourceObject {
        Id file = 0;
        std::string key, format;
        std::uint64_t ordinal = 0, offset = 0, size = 0, declared_slots = 0;
        bool remote_only = false;
        std::optional<std::uint64_t> ordinal_base;
        std::optional<std::string> content_revision;
    };
    /** @brief 按冻结目录过滤来源对象，结果只物化一个有界页面。 */
    struct SourceObjectQuery {
        Id version = 0;
        std::optional<Id> file;
        std::optional<std::vector<Id>> files;
        /// @brief 安装内相对路径集合，由 Repository 直接限定候选来源。
        std::optional<std::vector<std::string>> relative_paths;
        /// @brief 补齐局部名称计划时排除已覆盖的来源，与其他筛选相交。
        std::vector<std::string> excluded_relative_paths;
        std::string path_prefix, text, format;
        bool content_only = false;
        std::uint64_t offset = 0;
        std::uint32_t limit = 100;
    };
    /** @brief 一个来源对象页面及同一过滤视图的匹配总数。 */
    struct SourceObjectPage {
        std::vector<SourceObject> objects;
        std::uint64_t matched = 0;
    };
    /**
     * @brief 专用连接所属的文件索引准备区；append 有界写入 TEMP 文件，析构丢弃未提交单元。
     * @note 串行使用；不持有业务写锁，完成后只允许所属 Database 原子发布一次。
     */
    class FileIndexImport final {
    public:
        /** @brief 准备工作独占转交线程时更新取消令牌；不改变事务或发布边界。 */
        void set_stop_token(std::stop_token);
        FileIndexImport();
        ~FileIndexImport();
        FileIndexImport(FileIndexImport &&) noexcept;
        FileIndexImport &operator=(FileIndexImport &&) noexcept;
        bool append(std::span<const Asset>, diagnostics::Failure &);
        bool source(const IndexBinding &, diagnostics::Failure &);
        bool object(const IndexBinding &, const SourceObject &, diagnostics::Failure &);
        bool unit(const IndexBinding &, std::uint64_t, std::span<const AssetLocation>, diagnostics::Failure &);
        std::uint64_t count() const;
        /// @brief 已准备列载荷的逻辑字节估算，用于发布批次准入，不表示 RSS 或 SQLite 页数。
        std::uint64_t bytes() const;
        /// @brief 已成功提交且暂存页像较小的准备区可以在本轮刷新中交还给下一来源。
        bool reusable() const;
        const std::vector<std::string> &types() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        friend class Database;
        friend class FileIndexPublication;
    };
    /**
     * @brief 原子索引发布前准备的数据及期望的旧文件、依赖与版本记录。
     */
    struct PreparedFileIndex {
        File file;
        std::optional<File> expected;
        FileIndexImport assets;
        std::vector<File> dependencies, expected_dependencies;
        std::vector<Version> expected_versions;
        std::vector<std::uint32_t> dependency_slots;
        /// @brief publish 成功后表明目录事实是否实际变化；相同强制重读保留行及派生结果。
        bool changed = true;
        /// @brief 提供方在目录遍历中完成的文件名称修订；随同来源事务提交。
        std::optional<std::string> file_name_reader_revision;
        /// @brief 本次目录读取使用的布局修订，由来源事务提交。
        std::string layout_revision;
    };
    /**
     * @brief 一次目录刷新的串行发布连接；来源数和列载荷批次由统一内存策略限制。
     * @note 查询和发布须在 begin_file_publication 成功后独占串行调用。
     * @note 仅 publish 期间持有写锁；来源 lease 由调用方核验并持有到返回。成功后才可通知观察者。
     * 页缓存使用数据库独立软目标，额度随原生连接至实际关闭；退出释放页和暂存，不进入空闲连接池。
     */
    class FileIndexPublication final {
    public:
        /** @brief 批次间复用发布连接查询期望文件，不另行申请连接；仅允许独占串行调用。 */
        bool file(Id version,
            std::string_view relative_path,
            std::optional<File> &,
            diagnostics::Failure &,
            std::stop_token = {}) const;
        /** @brief 批次间读取传递依赖方，视图仅覆盖本次查询，提交仍重新核验期望事实。 */
        bool dependents(Id file, std::vector<File> &, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 批次间按来源摘要判断是否存在资产，不物化资产行。 */
        bool has_assets(Id file, bool &, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 批次间释放可回收的页并缩减额度；不得与 publish 并发或持有其事务。 */
        void reclaim_idle_memory();
        /** @brief 空库初建结束后集中建立检索索引；忽略迟到取消，仅在全部索引提交后成功。 */
        bool finish_indexes(diagnostics::Failure &, std::stop_token = {}, const IndexObserver & = {});
        FileIndexPublication();
        ~FileIndexPublication();
        FileIndexPublication(FileIndexPublication &&) noexcept;
        FileIndexPublication &operator=(FileIndexPublication &&) noexcept;
        /** @brief 原子发布一个有界批次；false 时本批次没有提交，输出仅在成功时有效。 */
        bool publish(std::span<PreparedFileIndex *const>,
            std::vector<std::vector<std::filesystem::path>> &affected_sources,
            diagnostics::Failure &,
            std::stop_token = {});

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        bool publish_one(PreparedFileIndex &,
            Id &published_file,
            std::vector<std::filesystem::path> &,
            diagnostics::Failure &,
            std::stop_token);
        friend class Database;
    };
    /** @brief 有界批次中的当前资产和显示名称成功标记；无标记时 reader_revision 为空。 */
    struct DisplayNameState {
        Asset asset;
        std::string reader_revision;
    };
    /** @brief 名称成功标记按来源和读取版本聚合的覆盖；空 name_reader 表示尚未成功完成。
     * @note 仅缺少浏览投影的根读取 locator 的公开身份，不读取名称正文或私有载荷。
     */
    struct DisplayNameCoverage {
        std::string relative_path, provider, family, format_version, source_reader, name_reader, type_id;
        std::uint64_t assets = 0;
        /// @brief 同一次覆盖查询中缺少持久浏览关系的资产身份。
        std::vector<std::string> missing_roots;
    };
    /** @brief 名称输出与其实际源修订、读取规则一起原子结算，避免重启后重复解析已就绪数据。 */
    struct NameReadiness {
        Id file = 0;
        std::string revision, reader_revision;
    };
    /** @brief 实际名称输入的安装内路径；缺失的可选文件也保留关系，新增时使旧名称失效。 */
    struct NameInput {
        Id version = 0;
        std::string relative_path;
    };
    /** @brief 已核验的本地化查找条件，用于新候选入库时逐资产失效。 */
    struct NameLookupInput {
        std::string type, domain;
        std::uint64_t key = 0;
    };
    /** @brief 名称更新及真实输入；发布时核验期望 locator，阻止旧结果覆盖新资产。 */
    struct NameUpdate {
        Id asset = 0;
        std::vector<std::uint8_t> expected_locator;
        std::vector<AssetName> names;
        std::vector<std::string> replace_languages;
        std::optional<std::string> reader_revision;
        /// @brief 有值时原子替换该条目的全部派生名称证据；空值不修改既有证据。
        std::optional<std::vector<DisplayNameDetail>> display_details;
        std::vector<NameInput> inputs;
        /// @brief 同批次共有的真实输入；与 inputs 合并去重后持久化，不复制整批依赖到每个目标。
        std::shared_ptr<const std::vector<NameInput>> shared_inputs;
        /// @brief 与本目标同目录的查找条件，包含未命中项。
        std::vector<NameLookupInput> lookups;
    };
    /** @brief 数据库来源记录；generation 只随本来源内容、配置或人工选择发布递增。 */
    struct DictionarySource {
        Id id = 0;
        names::Source source;
        std::string content_revision;
        std::uint64_t generation = 0;
    };
    /** @brief 导入暂存条目；domain 与规范化 key 共同确定候选所属键。 */
    struct DictionaryEntry {
        std::string domain;
        names::Key key = 0;
        std::string name;
    };
    /** @brief 当前词库输入清单；blob 保存远端 Git 对象身份或本地文件观察，rules 保存域及规则修订。 */
    struct DictionaryInput {
        std::string path, blob, rules;
        bool operator==(const DictionaryInput &) const = default;
    };
    /** @brief 同一域的有界名称查找请求；返回顺序与 keys 一致。 */
    struct DictionaryLookup {
        std::string domain;
        std::vector<names::Key> keys;
    };
    /** @brief 引用图节点，asset 可缺省；写入时核验非空资产的 expected_locator。 */
    struct ReferenceNode {
        std::string key;
        std::optional<Id> asset;
        std::optional<std::string> label, kind;
        std::vector<std::uint8_t> expected_locator;
        /// @brief 提供方对该声明节点的具体诊断，英文持久文本，不以无资产节点代替原因。
        std::optional<std::string> diagnostic;
    };
    /** @brief 引用图内的有向边，节点键和字段标识保持提供方原值。 */
    struct ReferenceEdge {
        std::string from, to, field, kind;
    };
    /** @brief 定义发布时在写事务内复核的目录与词库事实；只属于本次准备，不保存历史快照。 */
    struct DefinitionInputs {
        Id version = 0, dictionary = 0;
        std::uint64_t catalog_revision = 0, dictionary_generation = 0;
    };
    /** @brief 资产根下的持久引用图及覆盖声明；节点和边由 Database 原子替换。 */
    struct ReferenceGraph {
        Id id = 0, root = 0;
        std::string part, coverage;
        std::vector<ReferenceNode> nodes;
        std::vector<ReferenceEdge> edges;
        /// @brief 当前定义结果的输入修订和限制；不保存历史尝试，覆盖不足不等于过期。
        std::string read_revision, limitation_code, limitation_message;
        std::optional<DefinitionInputs> expected_inputs;
    };
    /** @brief 待原子发布的定义图和准备时的根定位；整批核验成功后提交。 */
    struct ReferencePublication {
        ReferenceGraph graph;
        std::vector<std::uint8_t> expected_root;
    };
    /** @brief 已提交定义的当前性与实际覆盖，限制原因在复用时仍须呈现。 */
    struct ReferenceReadiness {
        bool current = false;
        std::string coverage, limitation_code, limitation_message;
    };

} // namespace qcodex::database
