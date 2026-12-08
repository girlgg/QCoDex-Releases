#pragma once
#include <qcodex/catalog/service.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <map>
#include <mutex>
#include <set>

namespace qcodex::catalog {
    struct CatalogState {
        /// @brief 普通直接刷新与后台调用共用的进程内准入；不依赖任务队列保证互斥。
        std::atomic<bool> refresh_active = false;
        std::mutex mutex;
        /// @brief 名称数据库提交与缓存快照捕获的短期边界；不覆盖来源读取或外部回调。
        std::mutex names_view_mutex;
        std::uint64_t display_revision = 0;
        std::uint64_t instance_id = 0;
        std::map<std::string, catalog::CatalogRefresh> scans;
        std::map<std::string, std::string> named_files;
        /** @brief 最近一个数据库快照的类型小表；精确按 view_id 复用，不混入更新后的目录。 */
        struct TypeCounts {
            database::Id version = 0;
            std::uint64_t view = 0;
            std::vector<std::pair<std::string, std::uint64_t>> values;
        };
        std::optional<TypeCounts> type_counts;
        /// @brief 最近一次类型筛选计数，按冻结目录与去掉勾选类型的查询键复用。
        struct MatchingTypeCounts {
            std::string key;
            std::vector<std::pair<std::string, std::uint64_t>> values;
        };
        std::optional<MatchingTypeCounts> matching_type_counts;
        /// @brief 有界精确计数缓存；键包含目录、名称、词库与显示快照修订及查询条件。
        std::map<std::string, std::uint64_t> query_counts;
        /** @brief 名称快照连同核验过的目录、词库及读取规则；输入变化后不得复用旧失败。 */
        struct CachedDisplayName {
            asset::OccurrenceDisplayNames entry;
            database::DefinitionInputs inputs;
            std::string reader_revision;
        };
        using DisplayNames = std::map<std::string, CachedDisplayName>;
        std::shared_ptr<DisplayNames> display_names = std::make_shared<DisplayNames>();
    };
    /** @brief 一次读取持有的物理输入 lease 和冻结依赖；只在本次同步操作内复用。 */
    struct Service::SourceRead {
        std::vector<database::File> inputs;
        std::vector<database::Version> roots;
        std::vector<io::ReadOnlyFile> leases;
    };
    namespace detail {
        bool digest(std::initializer_list<std::string_view>,
            std::string &operation_output,
            diagnostics::Failure &operation_failure);
        bool catalog_id(
            const source::SourceContext &, std::string &operation_output, diagnostics::Failure &operation_failure);
        bool catalog_id(
            const database::Version &, std::string &operation_output, diagnostics::Failure &operation_failure);
        std::filesystem::path root(const source::SourceContext &);
        std::filesystem::path relative(const std::filesystem::path &, const std::filesystem::path &);
        bool version(database::ReadSession &,
            const source::SourceContext &,
            database::Version &operation_output,
            diagnostics::Failure &operation_failure);
        bool unhex(
            std::string_view, std::vector<std::uint8_t> &operation_output, diagnostics::Failure &operation_failure);
        std::string hex(std::span<const std::uint8_t>);
        bool prepare(const source::SourceContext &,
            const asset::SourceIndex &,
            const asset::SourceIdentityEntry &,
            std::string_view source_id,
            std::string_view catalog_id,
            database::Asset &operation_output,
            diagnostics::Failure &operation_failure);
        bool entry(const database::Asset &,
            const assets::SourceService &,
            const source::SourceContext &,
            catalog::CatalogEntry &operation_output,
            diagnostics::Failure &operation_failure,
            bool references_only = false);
        bool status(database::ReadSession &,
            const database::Version &,
            const source::SourceContext &,
            const assets::SourceService &,
            catalog::CatalogStatus &operation_output,
            diagnostics::Failure &operation_failure);
        bool source_ref(database::ReadSession &,
            const database::File &,
            asset::SourceRef &operation_output,
            diagnostics::Failure &operation_failure);
    } // namespace detail
} // namespace qcodex::catalog
