#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"
#include <qcodex/composition/characters.hpp>
#include <map>
#include <set>
#include <tuple>
#include <qcodex/catalog/contracts.hpp>

namespace qcodex::asset_readers::ff25::catalog_detail {
    class LocalizationCache;
    struct LocalizationTable;
}
namespace qcodex::asset_readers::ff25::roster_names {
    /** @brief 一次名称读取中同一固定 IReferences 的查询结果；不得跨读取或名称视图复用。 */
    struct LookupCache {
        /// @brief 仅由组装批处理启用，所有命中的语言表在发布前统一复核。
        bool verify_on_publish = false;
        std::set<std::shared_ptr<const asset::ISourceLease>> inputs;
        using SourceKey = std::tuple<std::string, std::optional<std::string>, std::string, std::string>;
        std::map<std::pair<std::filesystem::path, std::uint64_t>, std::vector<asset::AssetRef>> matches;
        /// @brief 同次读取中借用已核验的语言表，不延长缓存额度或文件租约。
        std::map<SourceKey, std::weak_ptr<const catalog_detail::LocalizationTable>> tables;
    };
    struct Tables {
        std::map<std::uint64_t, asset::DisplayNames> entries;
        std::vector<asset::SourceReceipt> sources;
        std::vector<asset::DisplayNameLookup> lookups;
        std::vector<composition::RosterBlocked> blocked;
        asset::DisplayNames lookup(std::uint64_t, std::string internal = {}) const;
    };
    bool read(const source::SourceContext &,
        const asset::AssetRef &,
        const catalog::IReferences &,
        const native::fastfile::PackageLoader &,
        std::span<const std::uint64_t>,
        const std::shared_ptr<cache::ICache> &,
        Tables &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        catalog_detail::LocalizationCache * = nullptr,
        LookupCache * = nullptr);
    std::optional<std::string> preferred(const asset::DisplayNames &);
} // namespace qcodex::asset_readers::ff25::roster_names
