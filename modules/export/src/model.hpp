#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include "geometry.hpp"
#include "transaction.hpp"
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct ModelExport {
        static constexpr std::string_view contract = "qcodex.model";
        std::vector<asset::SourceModel> documents;
        std::vector<localization::Text> warnings;
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_model(const SourceData &,
        const ExecuteRequest &,
        const ModelConfiguration &,
        ModelExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        ModelSkinning = ModelSkinning::supported);
    using ModelImages = std::vector<std::vector<std::optional<std::string>>>;
    bool prepare_model_images(ModelExport &,
        const ModelConfiguration &,
        Transaction &,
        ModelImages &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool record_model_lods(
        const ModelExport &, Transaction &, const std::filesystem::path &, diagnostics::Failure &operation_failure);
} // namespace qcodex::exporting::detail
