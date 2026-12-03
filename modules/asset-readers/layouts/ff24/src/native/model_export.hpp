#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include <qcodex/asset/model_source.hpp>
namespace qcodex::asset_readers::ff24::native {
    bool model_export_source(const serialization::Memory &,
        std::size_t,
        const asset::ModelGeometry &,
        const asset::AppearanceData &,
        asset::ModelSourceData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
