#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../native/world.hpp"
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/material/program_inputs.hpp>
namespace qcodex::asset_readers::ff25::native {
    class CdnStore;
    namespace fastfile {
        struct LoadedZone;
        class PackageLoader;
        class PackageRequest;
    }
} // namespace qcodex::asset_readers::ff25::native
namespace qcodex::asset_readers::ff25::catalog_detail {
    /// @brief 只记录几何根文件的安装目录候选和已应用补丁后的有效修订，不按依赖推断子版本。
    void describe_geometry_origin(
        asset::GeometryOrigin &, const source::SourceContext &, const native::fastfile::LoadedZone &);
    /// @brief 独立导出使用同一目录引用打开地形、地被及贴花伴随输入，绑定实际消费的来源。
    bool read_map_layers(native::fastfile::PackageRequest &,
        const native::fastfile::PackageGraph &,
        native::fastfile::zone::View,
        std::uint64_t,
        const catalog::IReferences &,
        native::WorldTransientSources &,
        const native::StreamReader &,
        const native::StreamReader &,
        const asset::SceneReadOptions &,
        native::WorldTerrainInputs *terrain_inputs,
        asset::SourceScene &,
        diagnostics::Failure &,
        std::stop_token);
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
