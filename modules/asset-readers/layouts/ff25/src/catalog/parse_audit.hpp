#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"
#include "../native/cdn.hpp"
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::asset_readers::ff25::catalog_detail {
    bool parse_audit(const source::SourceContext &,
        const std::filesystem::path &,
        const asset::ParseAuditOptions &,
        const native::fastfile::PackageLoader &,
        native::CdnStore &,
        const material::IProgramInputsResolver &,
        asset::SourceParseAudit &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const catalog::IReferences *references);
}
