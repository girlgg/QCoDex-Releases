#pragma once
#include <qcodex/export/options.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting::detail {
    struct ModelExport;
    class Transaction;
    using CastTexturePaths = std::vector<std::vector<std::optional<std::string>>>;
    bool prepare_cast_materials(ModelExport &,
        const ModelConfiguration &,
        Transaction &,
        std::vector<CastTexturePaths> &,
        diagnostics::Failure &,
        std::stop_token);
    bool write_cast(const std::filesystem::path &,
        std::span<const asset::SourceModel>,
        std::span<const CastTexturePaths>,
        float,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
