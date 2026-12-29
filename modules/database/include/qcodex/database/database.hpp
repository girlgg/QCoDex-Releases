#pragma once
#include <functional>
#include <qcodex/database/maintenance.hpp>
#include <qcodex/database/repositories.hpp>
#include <qcodex/database/temporary_set.hpp>

namespace qcodex::database {
    /** @brief 名称提取需要的嵌入对象与该单元的类型集合。 */
    struct NameObject {
        SourceObject object;
        std::vector<std::string> types;
    };
    /** @brief 同一文件内的精确名称核验键，根单元使用空键，序号已含对象基址。 */
    struct NameTargetKey {
        std::string unit;
        std::uint64_t ordinal = 0;
    };
    /** @brief 名称核验所需的原始字段，不加载已有显示名称或词库。 */
    struct NameIdentity {
        Id asset = 0;
        std::string type;
        std::optional<std::string> native_key;
        std::vector<std::uint8_t> locator;
    };

    /**
     * @brief 拥有同一只读事务和连接借用的查询会话，相关查询共享一个视图。
     * @note 会话仅允许独占串行使用；拥有连接及事务，析构结束读取，不借用前端对象。
     * 取消令牌持续用于本会话查询；失败输出无效，已有会话不混入后续名称发布。
     */
    class ReadSession final {
    public:
        ReadSession();
        ~ReadSession();
        ReadSession(ReadSession &&) noexcept;
        ReadSession &operator=(ReadSession &&) noexcept;
        bool versions(std::vector<Version> &, diagnostics::Failure &) const;
        bool version(Id, Version &, diagnostics::Failure &) const;
        bool files(Id version, std::vector<File> &, diagnostics::Failure &) const;
        /** @brief 读取此文件及其传递依赖，闭包在本会话的冻结事务中求值。 */
        bool inputs_for_file(Id file, std::vector<File> &, diagnostics::Failure &) const;
        /** @brief 按文件身份定位冻结记录，不枚举版本的全部文件。 */
        bool file(Id, File &, diagnostics::Failure &) const;
        /// @brief 在冻结视图内按版本及相对路径精确定位，缺失返回空值，不枚举整个版本。
        bool file(Id version, std::string_view relative_path, std::optional<File> &, diagnostics::Failure &) const;
        /// @brief 在当前只读事务内筛选直接名称，只投影命中的 locator 身份。
        bool match_direct_names(Id version,
            std::string_view directory,
            std::string_view type,
            std::uint64_t (*hash_name)(std::string_view),
            std::uint64_t key,
            std::vector<std::string> &ids,
            diagnostics::Failure &failure) const;
        bool name_counts(Id version, std::uint64_t &named, std::uint64_t &completed, diagnostics::Failure &) const;
        /** @brief 按类型索引读取名称标记覆盖的小型分组，不构建完整名称目标计划。 */
        bool display_name_coverage(Id version,
            std::span<const std::string> types,
            std::vector<DisplayNameCoverage> &,
            diagnostics::Failure &) const;
        bool display_names_ready(Id asset, std::string_view reader, bool &, diagnostics::Failure &) const;
        /** @brief 在同一冻结视图批量读取完整资产及成功标记；最多 512 个身份，缺失由调用者判定过期。 */
        bool display_name_states(Id version,
            std::span<const std::vector<std::uint8_t>>,
            std::vector<DisplayNameState> &,
            diagnostics::Failure &) const;
        /** @brief 返回缺失或读取版本失效的文件名称标记；只核对已提交主索引单元。 */
        bool pending_file_names(
            Id version, std::string_view reader, std::vector<std::string> &, diagnostics::Failure &) const;
        bool derivation_ready(const NameReadiness &, bool &, diagnostics::Failure &) const;
        bool source(Id file, IndexBinding &, diagnostics::Failure &) const;
        bool file_count(Id version, std::uint64_t &, diagnostics::Failure &) const;
        /// @brief 核对当前快照的资产二级索引及子串搜索投影是否均已提交，不把构建中目录宣称为查询就绪。
        bool query_indexes_ready(bool &, diagnostics::Failure &) const;
        /** @brief 只统计资产数量，不物化 locator、名称或类型列表。 */
        bool asset_count(Id version, std::uint64_t &, diagnostics::Failure &) const;
        /** @brief 按冻结版本汇总类型数量，独立于单个资产筛选和分页窗口。 */
        bool type_counts(
            Id version, std::vector<std::pair<std::string, std::uint64_t>> &, diagnostics::Failure &) const;
        bool object_count(Id version, std::uint64_t &, diagnostics::Failure &) const;
        bool object_counts(Id version, std::vector<std::pair<Id, std::uint64_t>> &, diagnostics::Failure &) const;
        bool objects(const SourceObjectQuery &, SourceObjectPage &, diagnostics::Failure &) const;
        /// @brief 从指定对象序号之后读取最多 1024 个内容对象及类型，空游标从首项开始。
        bool name_objects(
            Id file, std::optional<std::uint64_t> after, std::vector<NameObject> &, diagnostics::Failure &) const;
        /// @brief 同一冻结视图内按输入顺序核验最多 512 项；任一键缺失则失败。
        bool name_identities(
            Id file, std::span<const NameTargetKey>, std::vector<NameIdentity> &, diagnostics::Failure &) const;
        bool unit_types(Id file,
            const std::optional<std::string> &unit,
            std::vector<std::pair<std::string, std::uint64_t>> &,
            diagnostics::Failure &) const;
        bool query(const AssetQuery &, AssetPage &, diagnostics::Failure &) const;
        bool asset(
            std::span<const std::uint8_t> identity, Asset &, diagnostics::Failure &, Id dictionary_source = 0) const;
        bool asset_by_id(Id, Asset &, diagnostics::Failure &, Id dictionary_source = 0) const;
        /** @brief 下列词库查询与 lookup 共用本会话的冻结读取事务。 */
        bool dictionary_status(Id, names::Status &, diagnostics::Failure &) const;
        bool dictionary_page(Id, const names::Query &, names::Page &, diagnostics::Failure &) const;
        bool dictionary_candidates(
            Id, std::string_view, names::Key, std::vector<std::string> &, diagnostics::Failure &) const;
        bool dictionary_sources(std::vector<DictionarySource> &, diagnostics::Failure &) const;
        bool lookup(Id, const DictionaryLookup &, names::Snapshot &, diagnostics::Failure &) const;
        bool references(Id root, std::vector<ReferenceGraph> &, diagnostics::Failure &, bool reverse = false) const;
        /**
         * @brief 当前 Database 实例内的读取视图标识，与词库业务 generation 无关。
         * @note 其他连接或进程提交后新读取取得不同标识；重新打开数据库会使旧目录游标过期。
         * 只固定事务开始时的视图，不提供持久快照或跨进程可恢复游标。
         */
        std::uint64_t view_id() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        explicit ReadSession(std::unique_ptr<Impl>);
        friend class Database;
    };
    /**
     * @brief 统一拥有业务 schema、连接池、事务与维护的数据库所有者。
     */
    class Database final {
    public:
        static std::unique_ptr<Database> open(
            const std::filesystem::path &, std::shared_ptr<memory::Budget>, diagnostics::Failure &);
        ~Database();
        /// @brief 返回本数据库参与的共享 CPU 成本账本，供业务准备缓冲使用；SQL 页缓存仍由数据库分配。
        std::shared_ptr<memory::Budget> memory_budget() const;
        VersionRepository &versions() {
            return version_repository;
        }
        const VersionRepository &versions() const {
            return version_repository;
        }
        AssetRepository &assets() {
            return asset_repository;
        }
        const AssetRepository &assets() const {
            return asset_repository;
        }
        DictionaryRepository &dictionary() {
            return dictionary_repository;
        }
        const DictionaryRepository &dictionary() const {
            return dictionary_repository;
        }
        ReferenceRepository &references() {
            return reference_repository;
        }
        const ReferenceRepository &references() const {
            return reference_repository;
        }
        bool read(ReadSession &, diagnostics::Failure &, std::stop_token = {}) const;
        /**
         * @brief 为新来源开始独立的暂存事务。
         * @param[in,out] staging 空准备区或本库已发布的准备区。复用前清空上个来源的数据，失败后丢弃。
         */
        bool prepare_file_index(FileIndexImport &staging, diagnostics::Failure &, std::stop_token = {}) const;
        /** @brief 创建本次刷新的发布上下文；不在创建或等待准备期间占用写事务。 */
        bool begin_file_publication(FileIndexPublication &, diagnostics::Failure &, std::stop_token = {}) const;
        bool maintain(Maintenance &, diagnostics::Failure &, std::stop_token = {}) const;

    private:
        explicit Database(std::shared_ptr<State>, memory::Reclaimer);
        std::shared_ptr<State> state;
        VersionRepository version_repository;
        AssetRepository asset_repository;
        DictionaryRepository dictionary_repository;
        ReferenceRepository reference_repository;
        memory::Reclaimer pressure;
    };
} // namespace qcodex::database
