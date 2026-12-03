#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/source_input.hpp"

namespace qcodex::asset_readers::ff25 {
    bool inspect_source(const native::fastfile::SourceInputLoader &,
        const source::SourceContext &,
        const std::filesystem::path &,
        asset::SourceInspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const asset::SourceProgressSink &,
        asset::ISourceIndexSink *sink = nullptr,
        std::span<const std::string> types = {});
}
