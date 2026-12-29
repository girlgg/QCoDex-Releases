#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include <qcodex/asset/source.hpp>
#include "world_transients.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/asset/geometry_coverage.hpp>
namespace qcodex::asset_readers::ff25::native {
    /// @brief 网格拥有的顶点和索引通道容量，不含原生证据和共享控制块。
    std::uint64_t mesh_geometry_capacity(const asset::MeshData &mesh);
    /// @brief 区分常驻槽与外部分区的顶点及索引来源。
    struct SurfaceAddress {
        std::uint32_t zone, indices, vertices;
        bool operator==(const SurfaceAddress &) const = default;
    };
    /// @brief 同一来源组合的连续原始表面。缺失或未解码的行断开连续区间。
    struct SurfaceBlock {
        SurfaceAddress address;
        std::uint32_t first, mesh, count;
    };
    /// @brief 同步借用取景网格与寻址表，完整批次按原始表面号逐项校验。
    struct SurfaceReuse {
        const asset::SourceGeometryPreview *base = nullptr;
        const std::vector<SurfaceBlock> *addresses = nullptr;
        std::vector<SurfaceBlock> *record = nullptr;
        asset::SourceGeometryPreview::MapReads *reads = nullptr;
    };
    struct WorldGeometry {
        /// @brief 世界单位变换的来源表面号上界，附属表面需独立放置。
        std::uint32_t primary_limit = 0;
        asset::SceneMeshes meshes;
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
        const asset::GeometryReadProgressSink &progress = {},
        const SurfaceReuse &reuse = {});
} // namespace qcodex::asset_readers::ff25::native
