#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/names/dictionary.hpp>

namespace qcodex::asset_readers::ff24::catalog_detail {
    bool name_labels(
        asset::SourceAnimation &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceScene &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceModel &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceImage &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceMaterial &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::asset_readers::ff24::catalog_detail
