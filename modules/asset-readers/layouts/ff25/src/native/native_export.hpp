#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "cdn.hpp"
namespace qcodex::asset_readers::ff25::native {
    bool native_export_type(std::uint32_t hash);
    bool native_export(const source::SourceContext &,
        const asset::AssetRef &,
        const fastfile::PackageLoader &,
        CdnStore &,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *references);
} // namespace qcodex::asset_readers::ff25::native
