#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "model_geometry.hpp"
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/asset/scene.hpp>
namespace qcodex::asset_readers::ff24::native {
    /** @brief 解码文件放置的定点位置、四个无符号旋转分量和正的 half 缩放。
     * @note 此函数保留既有SceneReader的归一化公开矩阵，不宣称原Source32当前发布。
     */
    bool world_file_pose(ByteSpan, const WorldPlacementLayout &, asset::SceneTransform &, diagnostics::Failure &);
    /// @brief 读回旧版和附带来源布局的放置快照，并校验记录尺寸及字段范围。
    bool read_world_placement(const asset::ProviderPayload &, WorldPlacementSnapshot &, WorldPlacementLayout &);
    /// @brief 借用归档中的布局坐标解码旧版和当前 World 网格快照。
    bool read_world_mesh_snapshot(const asset::ProviderPayload &, WorldMeshSnapshot &, WorldMeshLayout &);
    float half_float(std::uint16_t);
    std::pair<asset::Vec3, asset::Vec4> packed_tangent(std::uint32_t);
    /// @brief 复杂表面的两个已验证压缩簇范围，附加范围的局部索引从零开始。
    struct TriangleClusterSplit {
        std::size_t base_clusters, base_faces, base_vertices;
    };
    /// @brief XSurf 与 World 压缩三角形共用的表尺寸、局部索引字段和查找行。
    struct TriangleClusterLayout {
        std::size_t cluster_stride, first_lookup, vertex_count, face_count, packed_offset;
        std::size_t lookup_stride, lookup_vertex;
    };
    /// @brief 从已核验的来源布局取得压缩三角形的盘面字段。
    TriangleClusterLayout triangle_cluster_layout(const iw_fastfile::RecordLayout &, const iw_fastfile::RecordLayout &);

    bool triangle_clusters(ByteSpan tables,
        ByteSpan lookup,
        ByteSpan packed,
        const TriangleClusterLayout &,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const TriangleClusterSplit *split = nullptr);
} // namespace qcodex::asset_readers::ff24::native
