#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool native_export(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
