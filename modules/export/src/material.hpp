#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include "transaction.hpp"
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    /// @brief 与已装入材质的图像一同保留实际读取收据，编码器各自管理警告。
    struct MaterialInput {
        asset::SourceMaterial source;
        std::vector<asset::SourceReceipt> image_sources;
    };
    struct MaterialExport {
        static constexpr std::string_view contract = "qcodex.material";
        std::shared_ptr<const MaterialInput> input;
        std::vector<localization::Text> warnings;
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_material(const PrepareRequest &,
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
