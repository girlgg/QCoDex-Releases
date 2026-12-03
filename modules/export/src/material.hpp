#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include "transaction.hpp"
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct MaterialExport {
        static constexpr std::string_view contract = "qcodex.material";
        asset::SourceMaterial source;
        std::vector<asset::SourceReceipt> image_sources;
        std::vector<localization::Text> warnings;
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_material(const SourceData &,
        const ExecuteRequest &,
        const MaterialConfiguration &,
        MaterialExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool encode_material(MaterialExport &,
        const MaterialConfiguration &,
        Transaction &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
