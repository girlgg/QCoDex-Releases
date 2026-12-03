#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transaction.hpp"
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct AudioExport {
        static constexpr std::string_view contract = "qcodex.audio";
        asset::SourceAudio source;
        bool verify(diagnostics::Failure &operation_failure) const;
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_audio(const SourceData &,
        const ExecuteRequest &,
        AudioExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool record_audio(const AudioExport &,
        Transaction &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::exporting::detail
