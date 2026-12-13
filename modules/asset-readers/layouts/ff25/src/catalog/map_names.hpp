#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"
#include "localization.hpp"
#include <map>
#include <mutex>

namespace qcodex::asset_readers::ff25::catalog_detail {
    bool verified_map_name(const std::filesystem::path &,
        std::uint64_t,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure);
    class MapNames final {
    public:
        MapNames(const native::fastfile::PackageLoader &packages, std::shared_ptr<cache::ICache> cache)
            : packages(packages), cache(std::move(cache)) {}
        bool read(const source::SourceContext &,
            std::span<const asset::DisplayNameTarget>,
            asset::SourceDisplayNames &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *,
            LocalizationCache &) const;

    private:
        const native::fastfile::PackageLoader &packages;
        std::shared_ptr<cache::ICache> cache;
    };
} // namespace qcodex::asset_readers::ff25::catalog_detail
