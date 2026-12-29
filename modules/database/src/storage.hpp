#pragma once
#include <qcodex/database/database.hpp>
#include <qcodex/sqlite/connection.hpp>
#include <qcodex/io/path.hpp>
#include <mutex>
#include <map>
#include <tuple>

namespace qcodex::database {
    namespace storage {
        struct ConnectionCharge {
            std::shared_ptr<memory::Budget> budget;
            memory::Lease pages;
            std::uint64_t sample(sqlite3 *);
            std::uint64_t sample(sqlite::Connection &db) {
                return sample(db.handle());
            }
        };
        struct CloseConnection {
            std::shared_ptr<ConnectionCharge> charge;
            void operator()(sqlite::Connection *connection) const {
                delete connection;
            }
        };
        using ConnectionOwner = std::unique_ptr<sqlite::Connection, CloseConnection>;
        bool open_connection(const std::filesystem::path &,
            bool write,
            std::shared_ptr<memory::Budget>,
            std::uint64_t quota,
            ConnectionOwner &,
            diagnostics::Failure &,
            std::stop_token = {});
    }
    /// @brief 组装列表按冻结视图、安装、词库、语言和查询范围复用有序根及物理成员。
    using AssemblyScope = std::tuple<std::uint64_t,
        Id,
        Id,
        std::string,
        std::string,
        bool,
        std::vector<std::string>,
        std::vector<std::string>>;
    struct AssemblyOrder {
        std::vector<Id> roots;
        std::map<Id, std::vector<std::string>> members;
        std::map<std::string, std::uint64_t> counts;
    };
    /** @brief 数据库实例资源；会话共享所有权，连接独占租借，观察连接不参与业务写入。 */
    struct State {
        std::filesystem::path path;
        /// @brief 启动装配的不可变提供方词库派生规则；业务发布前配置，此后只读。
        std::vector<names::DictionaryFile> dictionary_rules;
        /// @brief 专用只读观察连接；view_mutex 独占，data_version 只在此连接内比较。
        std::shared_ptr<memory::Budget> memory;
        storage::ConnectionOwner observer;
        std::timed_mutex view_mutex;
        std::int64_t observed_version = -1;
        std::uint64_t view_id = 0;
        /// @brief 按完整数据库快照与词库选择缓存包含搜索候选；连接始终独占使用。
        std::mutex search_mutex;
        std::map<std::string, std::shared_ptr<const std::vector<Id>>> search_candidates;
        std::map<AssemblyScope, std::shared_ptr<const AssemblyOrder>> assembly_orders;
        std::timed_mutex writer;
        std::mutex pool_mutex;
        std::vector<storage::ConnectionOwner> pool;
    };
    namespace storage {
        using Connection = sqlite::Connection;
        using Query = sqlite::Query;
        using Transaction = sqlite::TransactionScope;
        struct Lease {
            std::shared_ptr<State> state;
            ConnectionOwner db;
            /// @brief 隔离异常连接的重试跳过连接池；置位后归还时也直接关闭。
            bool isolated = false;
            Lease() = default;
            Lease(Lease &&) = default;
            Lease(const Lease &) = delete;
            ~Lease() {
                release();
            }
            /** @brief 事务和 statement 销毁后回收空闲页并归还；池规模来自统一策略，关闭在池锁外执行。 */
            void release();
            bool acquire(std::shared_ptr<State>, diagnostics::Failure &, std::stop_token = {});
        };
        /** @brief 成员逆序析构：事务先回滚，再归还连接，最后释放串行写锁；不调用业务回调。 */
        struct Write {
            std::unique_lock<std::timed_mutex> lock;
            Lease lease;
            Transaction tx;
            Write() = default;
            Write(Write &&) = default;
            bool begin(std::shared_ptr<State>, diagnostics::Failure &, std::stop_token);
            Connection &db() {
                return *lease.db;
            }
            bool commit(diagnostics::Failure &failure) {
                return tx.commit(failure);
            }
        };
        /// @brief 按菜单顺序取首个原始候选。只有派生词条时要求候选唯一。
        inline constexpr std::string_view effective_default_name_expression =
            "COALESCE(MIN(CASE WHEN derived=0 THEN name END), CASE WHEN COUNT(*)=1 THEN MIN(name) END)";
        /// @brief 查询与搜索均以手选名称优先，再使用默认名称。
        inline std::string effective_name_expression() {
            return "COALESCE(MAX(CASE WHEN selected=1 THEN name END)," +
                std::string(effective_default_name_expression) + ")";
        }
        /// @brief 在已开启的事务内实际读取主库，令连接在准备触发器和外键之前刷新结构缓存。
        bool pin_schema(Connection &, diagnostics::Failure &);
        /// @brief 重开连接后在调用者的事务中确认业务身份、版本和完整列集。
        bool verify_current_schema(Connection &, diagnostics::Failure &);
        bool initialize_schema(Connection &, const std::filesystem::path &, diagnostics::Failure &);
        /** @brief 打开时核对独立搜索格式，必要时在写事务内重建；不修改资产及名称事实。 */
        bool initialize_asset_search(Connection &, diagnostics::Failure &);
        /** @brief 在调用方写事务内重建去重文本及 trigram 索引，全部成功才标记可用。 */
        bool rebuild_asset_search(Connection &, diagnostics::Failure &, const IndexObserver & = {});
        /** @brief 填充已创建的内部 TEMP 候选表；命中键按当前快照解析后才关联资产。 */
        bool collect_search_candidates(
            Connection &, Id dictionary, std::string_view text, std::string_view table, diagnostics::Failure &);
        /** @brief 创建资产检索二级索引；空库构建结束及中断后重新打开时调用，不迁移业务数据。 */
        bool ensure_asset_indexes(Connection &, diagnostics::Failure &, const IndexObserver & = {});
        bool asset_indexes_ready(Connection &, bool &, diagnostics::Failure &);
        /** @brief 在来源发布事务内建立有实际查询方的可重建摘要；不扫描其他来源。 */
        /** @brief 名称批次只重算涉及文件的非本地化名称数，并递增所属版本的名称修订。 */
        bool summarize_names(
            Connection &, std::span<const Id> files, diagnostics::Failure &, const NameWriteObserver & = {});
        /** @brief 在当前目录写事务内为 temp.index_publication_files 中的文件补齐词库派生映射。 */
        bool extend_dictionary_variants(
            Connection &, std::span<const names::DictionaryFile>, diagnostics::Failure &, std::stop_token);
        bool versions(Connection &, std::vector<Version> &operation_output, diagnostics::Failure &operation_failure);
        bool files(Connection &, Id, std::vector<File> &operation_output, diagnostics::Failure &operation_failure);
        bool file(
            Connection &, Id version, std::string_view relative_path, std::optional<File> &, diagnostics::Failure &);
        bool dependents(Connection &, Id file, std::vector<File> &, diagnostics::Failure &);
        bool inputs_for_file(Connection &, Id, std::vector<File> &, diagnostics::Failure &);
        bool assets(Connection &,
            const AssetQuery &,
            AssetPage &operation_output,
            diagnostics::Failure &operation_failure,
            State *state = nullptr,
            std::uint64_t view = 0);
        bool asset(Connection &,
            std::span<const std::uint8_t>,
            Id,
            Asset &operation_output,
            diagnostics::Failure &operation_failure);
        bool asset_by_id(Connection &, Id, Id, Asset &operation_output, diagnostics::Failure &operation_failure);
        bool dictionary_candidates(
            Connection &, Id, std::string_view, names::Key, std::vector<std::string> &, diagnostics::Failure &);
        bool dictionary_page(
            Connection &, Id, std::string_view, const names::Query &, names::Page &, diagnostics::Failure &);
        bool sources(
            Connection &, std::vector<DictionarySource> &operation_output, diagnostics::Failure &operation_failure);
        bool lookup(Connection &,
            Id,
            const DictionaryLookup &,
            names::Snapshot &operation_output,
            diagnostics::Failure &operation_failure);
        bool identity(Connection &, Id, names::Identity &, std::string &, diagnostics::Failure &);
        bool status(Connection &, Id, names::Status &operation_output, diagnostics::Failure &operation_failure);
        bool references(Connection &,
            Id,
            bool,
            std::vector<ReferenceGraph> &operation_output,
            diagnostics::Failure &operation_failure);
        bool invalidate(Connection &,
            std::span<const Id>,
            diagnostics::Failure &operation_failure,
            std::vector<std::filesystem::path> *affected_sources = nullptr);
        bool prepare_names(Connection &, Query &, diagnostics::Failure &);
        bool insert_names(Query &, Id, std::span<const AssetName>, diagnostics::Failure &operation_failure);
        bool check_version(Connection &, const Version &, diagnostics::Failure &);
        bool check_file(Connection &, const File &, diagnostics::Failure &operation_failure);
        File file(const Query &);
        std::string like(std::string_view);
    } // namespace storage
    struct ReadSession::Impl {
        storage::Lease lease;
        storage::Transaction tx;
        std::uint64_t view_id;
        /// @brief 只在本事务中复用直接名称的反查结果，不跨目录修订保存行号。
        struct DirectNames {
            Id version{};
            std::string directory, type;
            std::uint64_t (*hash_name)(std::string_view) = nullptr;
            memory::Lease memory;
            std::vector<std::pair<std::uint64_t, Id>> rows;
        } direct_names;
        Impl(storage::Lease c, storage::Transaction t, std::uint64_t g)
            : lease(std::move(c)), tx(std::move(t)), view_id(g) {}
    };
} // namespace qcodex::database
