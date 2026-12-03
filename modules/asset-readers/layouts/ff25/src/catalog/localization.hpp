#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"
#include <map>

namespace qcodex::asset_readers::ff25::catalog_detail {
    struct LocalizationTable {
        asset::SourceLocalization source;
        struct Index {
            std::size_t row;
            bool conflict = false;
        };
        std::map<std::uint64_t, Index> rows;
        /** @brief 借用唯一拥有的原始行；同键冲突通过 diagnostic 返回，不修改原始证据。 */
        const asset::LocalizedEntry *find(std::uint64_t, std::optional<asset::DataDiagnostic> &diagnostic) const;
    };
    /// @brief 单个串行名称任务的局部索引；对象沿用共享 CPU 租约。
    class LocalizationCache {
    public:
        std::shared_ptr<const LocalizationTable> get(const std::string &);
        void retain(std::string, std::shared_ptr<const LocalizationTable>, const memory::Policy &);

    private:
        struct Item {
            std::string key;
            std::shared_ptr<const LocalizationTable> value;
            std::size_t bytes;
        };
        std::vector<Item> items;
        std::size_t bytes = 0;
    };
    bool localization_table(const source::SourceContext &,
        const std::filesystem::path &,
        const native::fastfile::PackageLoader &,
        const std::shared_ptr<cache::ICache> &,
        std::shared_ptr<const LocalizationTable> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<native::EmbeddedRegion> region = {},
        const asset::SourceProgressSink &progress = {},
        const asset::LocalizationReadOptions & = {},
        LocalizationCache * = nullptr);
    bool deterministic_name_error(std::string_view);
    bool localization_lookups_current(std::span<const asset::DisplayNameLookup>,
        const catalog::IReferences &,
        bool &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::catalog_detail
