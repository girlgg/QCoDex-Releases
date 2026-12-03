#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>

namespace qcodex::exporting::detail {
    using Matrix = std::array<std::array<double, 4>, 4>;
    asset::BoneTransform reference_local(const asset::SkeletonData &, std::size_t);
    std::vector<Matrix> bind_globals(const asset::SkeletonData &, float);
    bool require_exportable_model(const asset::SourceModel &, diagnostics::Failure &operation_failure);
} // namespace qcodex::exporting::detail
