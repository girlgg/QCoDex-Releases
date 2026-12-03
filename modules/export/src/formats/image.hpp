#pragma once
#include "../source_exporter.hpp"
#include <qcodex/export/results.hpp>
namespace qcodex::exporting::detail {
    struct ImageExport {
        static constexpr std::string_view contract = "qcodex.image";
        asset::SourceImage source;
        asset::AssetRef ref;
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
        ImageExportDetails details(std::string_view format) const;
    };
    bool prepare_image(const SourceData &,
        const ExecuteRequest &,
        const ImageConfiguration &,
        bool png,
        ImageExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool encode_image(ImageExport &,
        const ImageConfiguration &,
        Transaction &,
        bool png,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
