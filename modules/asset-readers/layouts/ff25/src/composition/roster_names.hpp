#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"
#include <qcodex/composition/characters.hpp>
#include <map>
#include <qcodex/catalog/contracts.hpp>

namespace qcodex::asset_readers::ff25::catalog_detail {
    class LocalizationCache;
}
namespace qcodex::asset_readers::ff25::roster_names {
    /** @brief 一次名称读取中同一固定 IReferences 的查询结果；不得跨读取或名称视图复用。 */
    using LookupCache = std::map<std::pair<std::filesystem::path, std::uint64_t>, std::vector<catalog::CatalogEntry>>;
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
