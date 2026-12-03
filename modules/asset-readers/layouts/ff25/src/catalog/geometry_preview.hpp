#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::asset_readers::ff25::native {
    class CdnStore;
    namespace fastfile {
        class PackageLoader;
        class PackageRequest;
    }
} // namespace qcodex::asset_readers::ff25::native
namespace qcodex::asset_readers::ff25::catalog_detail {
    class GeometryPreviewReader {
    public:
        GeometryPreviewReader(const native::fastfile::PackageLoader &packages,
            native::CdnStore &cdn,
            const material::IProgramInputsResolver &programs,
            const names::IDictionary &dictionary)
            : packages(packages), cdn(cdn), programs(programs), dictionary(dictionary) {}
        bool read(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::GeometryPreviewOptions &,
            asset::GeometryPreviewSource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const catalog::IReferences *) const;

    private:
        bool candidate(const source::SourceContext &,
            const asset::AssetRef &,
            const asset::GeometryPreviewOptions &,
            asset::GeometryPreviewSource &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            bool dependencies,
            native::fastfile::PackageRequest &,
            const catalog::IReferences *,
            bool *structure_headers_consulted = nullptr) const;
        const native::fastfile::PackageLoader &packages;
        native::CdnStore &cdn;
        const material::IProgramInputsResolver &programs;
        const names::IDictionary &dictionary;
    };
} // namespace qcodex::asset_readers::ff25::catalog_detail
