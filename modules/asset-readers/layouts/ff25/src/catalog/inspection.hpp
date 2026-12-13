#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/fastfile/package.hpp"

namespace qcodex::asset_readers::ff25 {
    struct ModelLayouts;

    inline constexpr auto model_names_revision = "ff25-file-names63-native-9";
    asset::NameEvidence model_name_evidence(native::fastfile::ModelName &, const std::string &);
    bool inspect_source(const native::fastfile::PackageLoader &,
        const ModelLayouts &,
        const source::SourceContext &,
        const std::filesystem::path &,
        asset::SourceInspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const asset::SourceProgressSink &,
        asset::ISourceIndexSink *sink = nullptr,
        std::span<const std::string> types = {});
}
