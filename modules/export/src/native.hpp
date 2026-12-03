#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/export/exporter.hpp>
#include "transaction.hpp"
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::exporting::detail {
    struct NativeExport {
        static constexpr std::string_view contract = "qcodex.native";
        asset::SourceNative source;
        bool verify(diagnostics::Failure &operation_failure) const {
            if (!source.lease) {
                operation_failure = diagnostics::Failure{"invalid_export",
                    qcodex::localization::message("message.native.native_extraction_lacks_a_source_lease")};
                return false;
            }
            return source.lease->verify(operation_failure);
        }
        bool inputs(std::string &operation_output, diagnostics::Failure &operation_failure) const;
    };
    bool prepare_native(const SourceData &,
        const ExecuteRequest &,
        NativeExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool encode_native(const NativeExport &, Transaction &, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::exporting::detail
