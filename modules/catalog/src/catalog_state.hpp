#pragma once
#include <qcodex/catalog/service.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <condition_variable>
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
        /// @brief 目录提交时的不可变扫描事实。读取者固定同版本、修订及发现范围的证据。
        struct Scan {
            database::Id version;
            std::uint64_t revision;
            source::SourceContext scope;
            CatalogStatus status;
            std::vector<CatalogFailure> failures;

            bool matches(const database::Version &current, const source::SourceContext &source) const;
        };
        std::map<std::string, std::shared_ptr<const Scan>> scans;
        std::condition_variable_any scan_changed;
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
    /** @brief 持有物理输入 lease 和冻结依赖。批量读取按同一来源分组，只共享已核验的不可变快照。 */
    struct Service::SourceRead {
        std::optional<asset::AssetRef> sample;
        std::vector<database::File> inputs;
        std::vector<database::Version> roots;
        std::vector<io::ReadOnlyFile> leases;
    };
    namespace detail {
        /// @brief 外部缺失未获证明时合并在途目录核验。调用者须先释放原读取会话，成功后重新冻结。
        bool ensure_directory(const Service &,
            CatalogState &,
            database::Database &,
            const source::SourceContext &,
            diagnostics::Failure &,
            std::stop_token);
        /** @brief 默认解释和已保存的来源配置可以持久化；命令行临时覆盖仅进入请求缓存。 */
        inline bool persist_display_names(const source::SourceContext &context) {
            if (!context.text_encoding.empty() && !context.text_encoding_from_settings) {
                return false;
            }
            for (const auto &member : context.members) {
                if (!persist_display_names(member)) {
                    return false;
                }
            }
            for (const auto &ancestor : context.ancestor_sources) {
                if (!persist_display_names(ancestor)) {
                    return false;
                }
            }
            return true;
        }
        /** @brief 名称解释的完整请求身份；聚合安装的成员配置也必须隔离缓存和默认持久证据。 */
        inline std::string text_encoding_key(const source::SourceContext &context) {
            io::FieldWriter fields;
            fields.text(context.text_encoding);
            bool explicit_encoding = !context.text_encoding.empty();
            const auto append = [&](const auto &contexts) {
                fields.number(contexts.size());
                for (const auto &member : contexts) {
                    const auto key = text_encoding_key(member);
                    explicit_encoding |= !key.empty();
                    const auto path = member.asset_root.generic_u8string();
                    fields.text(std::string_view(reinterpret_cast<const char *>(path.data()), path.size()));
                    fields.text(key);
                }
            };
            append(context.members);
            append(context.ancestor_sources);
            return explicit_encoding ? fields.token() : std::string{};
        }
        /// @brief 成员描述已携带自己的编码。旧目录尾部的聚合配置不属于该资产的读取依赖。
        inline bool current_display_reader(std::string_view stored, std::string_view reader) {
            return stored.substr(0, stored.find(":qcf1:")) == reader;
        }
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
