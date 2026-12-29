#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "models.hpp"
#include "world_transients.hpp"
#include "materials.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::asset_readers::ff25::native {
    /// @brief 取景表面的输入证明。仅冻结世界与实际读到的分区，不包含图像和后续环境资源。
    struct WorldSurfaceState : asset::SourceGeometryPreview::MapState {
        asset::SourceReceipt inputs;
    };

    /// @brief 本批原始证明与借用档位的证明分开保存，避免继承整条历史链。
    void collect_world_inputs(
        asset::SourceGeometryPreview &preview, std::vector<std::shared_ptr<const asset::ISourceLease>> &borrowed);
    /// @brief 在完整来源核验成功后登记可复用的只读档位，索引不延长网格寿命。
    void publish_world_blocks(const asset::SourceGeometryPreview &preview);
    /// @brief 地被和地形共用的同源输入，图持有各自的根视图。未提供时由原生包解析引用。
    struct WorldTerrainInputs {
        WorldZoneSource terrain, height, cutout;
    };

    /// @brief 从已冻结的地表页和原生覆盖产生静态地图网格和无光照材质。
    bool prepare_map_surfaces(asset::SourceScene &, diagnostics::Failure &, std::stop_token);
    bool read_world(const fastfile::PackageGraph &,
        fastfile::zone::View wrapper,
        const ModelStreamReader &,
        MaterialReader &,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        asset::GeometryCoverage *coverage = nullptr,
        const asset::AssetRef *root = nullptr,
        const WorldZoneReader &external = {},
        const asset::GeometryReadProgressSink &progress = {},
        bool coarse_static_lods = false,
        const WorldTerrainInputs &clutter = {},
        const asset::SceneLodSelection &select_lods = {},
        bool overview = false,
        memory::Lease *geometry_charge = nullptr,
        asset::SourceGeometryPreview *preview = nullptr,
        const asset::SourceGeometryPreview *base = nullptr);
    bool read_world_data(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const ModelStreamReader &,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        asset::GeometryCoverage *,
        const asset::AssetRef *,
        const WorldZoneReader &external = {});

} // namespace qcodex::asset_readers::ff25::native
