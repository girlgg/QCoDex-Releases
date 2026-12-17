#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "world_transients.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset/geometry_coverage.hpp>
namespace qcodex::asset_readers::ff25::native {
    struct WorldGeometry {
        /// @brief 世界单位变换的来源表面号上界，附属表面需独立放置。
        std::uint32_t primary_limit = 0;
        std::vector<asset::MeshData> meshes;
        std::vector<std::optional<fastfile::zone::View>> materials;
        std::vector<std::uint32_t> zones;
        std::vector<asset::DataDiagnostic> diagnostics;
    };
    /** @brief 取得与当前 World 绘制选择一致的常驻共享顶点字节；输出借用 PackageGraph 的存储。 */
    bool read_world_shared_vertices(const fastfile::PackageGraph &,
        fastfile::zone::View surface_table,
        const FeatureRecord &layout,
        std::uint32_t source_slot,
        fastfile::ByteSpan &,
        diagnostics::Failure &);
    bool read_world_geometry(const fastfile::PackageGraph &,
        fastfile::zone::View body,
        WorldGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        asset::GeometryCoverage *coverage = nullptr,
        const asset::AssetRef *root = nullptr,
        const WorldZoneReader &external = {},
        const asset::GeometryReadProgressSink &progress = {});
} // namespace qcodex::asset_readers::ff25::native
