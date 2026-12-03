#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "model_geometry.hpp"
#include <qcodex/asset/scene.hpp>
namespace qcodex::asset_readers::ff24::native {
    /** @brief 解码原24B文件放置；position为signedi32/4096，q为四u16，scale为正half。
     * @note 此函数保留既有SceneReader的归一化公开矩阵，不宣称原Source32当前发布。
     */
    bool world_file_pose(ByteSpan, asset::SceneTransform &, diagnostics::Failure &);
    float half_float(std::uint16_t);
    std::pair<asset::Vec3, asset::Vec4> packed_tangent(std::uint32_t);
    /// @brief 复杂表面的两个已验证压缩簇范围，附加范围的局部索引从零开始。
    struct TriangleClusterSplit {
        std::size_t base_clusters, base_faces, base_vertices;
    };
    bool triangle_clusters(ByteSpan tables,
        ByteSpan lookup,
        ByteSpan packed,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const TriangleClusterSplit *split = nullptr);
} // namespace qcodex::asset_readers::ff24::native
