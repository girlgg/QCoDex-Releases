#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/names/dictionary.hpp>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 由完整原生键核验的声音逻辑名称及其声明语言；不代替实际流来源。 */
    struct AudioNameLanguage {
        std::string name, language;
    };
    bool audio_name_languages(std::uint64_t,
        const names::IDictionary &,
        std::vector<AudioNameLanguage> &,
        names::SnapshotState &,
        diagnostics::Failure &,
        std::stop_token);
    bool name_labels(
        asset::SourceModel &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceAnimation &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceSkeleton &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceScene &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(asset::SourceGeometryPreview &,
        const names::IDictionary &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool name_labels(
        asset::SourceMaterial &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
    bool name_labels(
        asset::SourceImage &, const names::IDictionary &, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::asset_readers::ff25::native
