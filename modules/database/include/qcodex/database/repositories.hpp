#pragma once
#include <qcodex/database/records.hpp>

namespace qcodex::database {
    /** @brief 名称事务内的当前操作与本批工作量。回调不得重入数据库，写入计数不代表提交成功。 */
    enum class NameWriteStep {
        waiting,
        verify,
        update,
        readiness,
        summarize,
        commit
    };
    using NameWriteObserver = std::function<void(NameWriteStep, std::size_t, std::size_t)>;

    /**
     * @brief 安装根、来源文件观察和依赖维护的业务访问入口。
     */
    class VersionRepository final {
    public:
        bool list(std::vector<Version> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool add(const std::filesystem::path &,
            Version &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /**
         * @brief 短只读查询核验登记 ID 与规范化根路径，变更或移除返回 source_changed。
         * @note 不核验物理来源，不锁住返回后的登记状态；需原子变更时使用 expected 重载。
         */
        bool matches(const Version &expected, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 写事务内核验 expected 的 ID/root，再清理依赖和文件并迁移登记；失败不发布部分变更。 */
        bool relocate(
            const Version &expected, const std::filesystem::path &, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 写事务内核验 expected 的 ID/root，再清理依赖并移除登记；提交后的迟到取消不改写成功。 */
        bool remove(const Version &expected, diagnostics::Failure &, std::stop_token = {}) const;
        bool relocate(
            Id, const std::filesystem::path &, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool remove(Id, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        /** @brief 读取登记根下已提交的物理来源绑定，不读取资产行或访问游戏目录。 */
        bool indexed_sources(
            const Version &expected, std::vector<IndexedSource> &, diagnostics::Failure &, std::stop_token = {}) const;
        bool files(Id,
            std::vector<File> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool file(Id version,
            std::string_view relative_path,
            std::optional<File> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool inputs_for_file(Id,
            std::vector<File> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool inputs(Id version,
            std::vector<File> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool dependents(Id,
            std::vector<File> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool remove_files(std::span<const Id>, diagnostics::Failure &operation_failure, std::stop_token = {}) const;

    private:
        explicit VersionRepository(std::shared_ptr<State> s) : state(std::move(s)) {}
        std::shared_ptr<State> state;
        friend class Database;
    };
    /**
     * @brief 资产查询和名称原子发布入口，SQL 与事务留在 Database。
     */
    class AssetRepository final {
    public:
        /// @brief 原生解析结果按用途隔离，载荷和修订验证归来源读取器。
        enum class NativeKind {
            requests = 1,
            layout = 2
        };
        /// @brief 读取有界的可重建载荷，未命中或数据库不可用时返回空值。
        std::vector<std::uint8_t> native_artifact(NativeKind, std::string_view, std::stop_token) const;
        /// @brief 以同一事务提交一批已核验的来源槽和不透明二进制载荷。
        bool store_native_artifacts(
            NativeKind, std::span<const std::pair<std::string, std::string>>, std::stop_token) const;

        bool query(const AssetQuery &,
            AssetPage &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool asset(std::span<const std::uint8_t>,
            Asset &operation_output,
            diagnostics::Failure &operation_failure,
            Id dictionary_source = 0,
            std::stop_token = {}) const;
        bool publish_names(std::span<const NameUpdate>,
            bool &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            std::span<const File> expected_files = {},
            Id version = 0,
            std::span<const NameReadiness> readiness = {},
            std::vector<Id> *changed_assets = nullptr,
            const DefinitionInputs *expected_inputs = nullptr,
            const NameWriteObserver &observe = {}) const;
        bool clear_import(Id version,
            std::string_view import_key,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;

    private:
        explicit AssetRepository(std::shared_ptr<State> s) : state(std::move(s)) {}
        std::shared_ptr<State> state;
        friend class Database;
    };
    /**
     * @brief 拥有文件支持的连接局部暂存表；分批去重，析构清理，未发布数据不进入正式词库。
     * @note 串行使用；取消和失败丢弃暂存。发布事务核验来源后统一替换，不持有全量条目。
     */
    class DictionaryImport final {
    public:
        DictionaryImport();
        ~DictionaryImport();
        DictionaryImport(DictionaryImport &&) noexcept;
        DictionaryImport &operator=(DictionaryImport &&) noexcept;
        bool append(std::span<const DictionaryEntry>, diagnostics::Failure &);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        friend class DictionaryRepository;
    };
    /**
     * @brief 名称词库来源、候选及选择的数据库访问入口。
     */
    class DictionaryRepository final {
    public:
        /// @brief 在同一写事务内复核目录定位并合并本地发现。
        bool add_candidates(const names::Identity &,
            std::span<const names::Candidate>,
            names::Addition &,
            diagnostics::Failure &,
            std::stop_token) const;
        bool sources(std::vector<DictionarySource> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool add_source(const names::Source &,
            DictionarySource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool update_source(
            Id, const names::Source &, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool remove_source(Id, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool status(
            Id, names::Status &operation_output, diagnostics::Failure &operation_failure, std::stop_token = {}) const;
        bool lookup(Id,
            const DictionaryLookup &,
            names::Snapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool page(Id,
            std::string_view domain,
            const names::Query &,
            names::Page &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        bool candidates(Id,
            std::string_view domain,
            names::Key,
            std::vector<std::string> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;
        /** @brief 写事务内核验可选 expected 的完整身份及候选存在性，再原子保存选择。 */
        bool select_name(Id,
            std::string_view domain,
            names::Key,
            const std::optional<std::string> &,
            diagnostics::Failure &operation_failure,
            std::stop_token = {},
            const names::Identity *expected = nullptr) const;
        /** @brief 建立本仓库所属的专用 TEMP 连接；调用方按有界批次 append，析构丢弃未发布内容。 */
        bool prepare_import(DictionaryImport &, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 在同一读取视图比较已提交清单。内容一致时只在需要时提交来源修订。
         * @param[in] inputs 按路径升序排列、每个物理路径一项的已核验输入清单。
         * @param[out] committed_inputs 本次比较时的已提交清单，供发布复核。
         * @param[out] operation_output 清单一致时返回当前状态，清单变化时只返回 changed_files。
         */
        bool compare_import(const DictionarySource &,
            std::span<const DictionaryInput>,
            std::string_view content_revision,
            std::vector<DictionaryInput> &committed_inputs,
            names::ImportReport &operation_output,
            diagnostics::Failure &,
            std::stop_token,
            const names::ProgressSink &) const;
        /** @brief 为现有本地词库补齐提供方派生规则；规则和内容修订相同则复用，不读取游戏文件。 */
        bool prepare_variants(
            std::span<const names::DictionaryFile>, diagnostics::Failure &, std::stop_token = {}) const;
        /**
         * @brief 全部准备成功后核验 expected 并原子发布暂存条目与当前输入清单，返回差集统计。
         * @param[in] allow_discarded_choices 为 false 且存在手选损失时，仅发布差集统计，committed 为 false。
         * @note prepared 必须来自本仓库且仅发布一次；失败不修改正式数据，提交后的迟到取消不改写成功。
         */
        bool replace_source_entries(const DictionarySource &,
            DictionaryImport &,
            std::span<const DictionaryInput> committed_inputs,
            std::span<const DictionaryInput> inputs,
            std::string_view content_revision,
            std::uint64_t changed_files,
            names::ImportReport &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const names::ProgressSink &,
            bool allow_discarded_choices) const;

    private:
        explicit DictionaryRepository(std::shared_ptr<State> s) : state(std::move(s)) {}
        std::shared_ptr<State> state;
        friend class Database;
    };
    /**
     * @brief 单根组装浏览记录。写入时附带依赖资产身份和需要跟踪的候选原生键。
     */
    struct AssemblyPageRow {
        std::vector<std::uint8_t> identity;
        std::string status, payload;
        std::vector<std::vector<std::uint8_t>> dependencies;
        std::vector<std::string> keys;
    };
    /// @brief 管理已核验的引用、完整关系和独立的浏览投影。
    class ReferenceRepository final {
    public:
        /// @brief 单次借用连接读取一页浏览投影，不恢复来源文件。
        bool assembly_page(
            const DefinitionInputs &, std::span<AssemblyPageRow>, diagnostics::Failure &, std::stop_token) const;
        /// @brief 按冻结目录版本原子提交本批根、解析状态及反向依赖。
        bool publish_assembly(
            const DefinitionInputs &, std::span<const AssemblyPageRow>, diagnostics::Failure &, std::stop_token) const;
        /// @brief 按版本和根资产定位可重建的组装关系快照。未命中返回空文本。
        bool read_roster(Id, std::span<const std::uint8_t>, std::string &, diagnostics::Failure &, std::stop_token) const;
        /// @brief 仅当冻结的目录修订仍有效时，原子替换单根快照。
        bool save_roster(const DefinitionInputs &, std::span<const std::uint8_t>, std::string_view, diagnostics::Failure &, std::stop_token) const;
        /** @brief 在一个事务内核验并替换同一来源的定义图；失败不提交该批。 */
        bool replace_graphs(std::span<const ReferencePublication>, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 核对当前定义输入修订，分别返回覆盖与限制；部分结果也可在输入未变时复用。 */
        bool readiness(Id root,
            std::string_view part,
            std::string_view revision,
            ReferenceReadiness &,
            diagnostics::Failure &,
            std::stop_token = {}) const;
        bool query(Id root,
            std::vector<ReferenceGraph> &operation_output,
            diagnostics::Failure &operation_failure,
            bool reverse = false,
            std::stop_token = {}) const;
        bool clear(Id root,
            std::string_view part,
            std::span<const std::uint8_t> expected_root,
            diagnostics::Failure &operation_failure,
            std::stop_token = {}) const;

    private:
        explicit ReferenceRepository(std::shared_ptr<State> s) : state(std::move(s)) {}
        std::shared_ptr<State> state;
        friend class Database;
    };
} // namespace qcodex::database
