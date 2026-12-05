#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include <qcodex/asset/model_source.hpp>
namespace qcodex::asset_readers::ff25::native {
    bool model_export_source(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const asset::ModelGeometry &,
        const asset::AppearanceData &,
        std::vector<asset::MaterialSourceData>,
        asset::ModelSourceData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
