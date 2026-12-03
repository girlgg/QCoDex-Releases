#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting::detail {
    using CastTexturePaths = std::vector<std::vector<std::optional<std::string>>>;
    bool write_cast(const std::filesystem::path &,
        std::span<const asset::SourceModel>,
        std::span<const CastTexturePaths>,
        float,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
