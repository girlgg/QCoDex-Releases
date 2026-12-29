#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "fastfile/transport.hpp"
#include "geometry_evidence.hpp"
#include <qcodex/asset/model.hpp>
#include <bit>

namespace qcodex::asset_readers::iw_fastfile {
    struct RecordLayout;
}

namespace qcodex::asset_readers::ff25::native::geometry {
    using fastfile::Bytes;
    using fastfile::ByteSpan;
    using iw_fastfile::RecordLayout;
    inline constexpr std::string_view surface_buffer_offsets[] = {
        "position_offset", "uv_offset", "frame_offset", "remap_offset", "meshlet_offset", "index_bits_offset"};
    inline bool range(ByteSpan b,
        std::size_t at,
        std::size_t size,
        ByteSpan &operation_output,
        diagnostics::Failure &operation_failure) {
        if (at > b.size() || size > b.size() - at) {
            operation_failure = diagnostics::Failure{
                "invalid_content", localization::message("message.geometry.native_geometry_range_exceeds_its_input")};
            return false;
        }
        operation_output = b.subspan(at, size);
        return true;
    }
    inline bool u16(
        ByteSpan b, std::size_t at, std::uint16_t &operation_output, diagnostics::Failure &operation_failure) {
        ByteSpan r;
        if (!range(b, at, 2, r, operation_failure)) {
            return false;
        }
        operation_output = std::uint16_t(r[0]) | (std::uint16_t(r[1]) << 8);
        return true;
    }
    inline bool u32(
        ByteSpan b, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
        ByteSpan r;
        if (!range(b, at, 4, r, operation_failure)) {
            return false;
        }
        std::uint32_t v = 0;
        for (std::size_t n = 0; n < 4; ++n) {
            v |= std::uint32_t(r[n]) << (n * 8);
        }
        operation_output = std::move(v);
        return true;
    }
    inline bool u64(
        ByteSpan b, std::size_t at, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        ByteSpan r;
        if (!range(b, at, 8, r, operation_failure)) {
            return false;
        }
        std::uint64_t v = 0;
        for (std::size_t n = 0; n < 8; ++n) {
            v |= std::uint64_t(r[n]) << (n * 8);
        }
        operation_output = std::move(v);
        return true;
    }
    inline bool f32(ByteSpan b, std::size_t at, float &operation_output, diagnostics::Failure &operation_failure) {
        std::uint32_t word;
        if (!u32(b, at, word, operation_failure)) {
            return false;
        }
        operation_output = std::bit_cast<float>(word);
        return true;
    }
    float half(std::uint16_t);
    /// @brief 有限float按最近偶数舍入为原生binary16存储位；超出范围产生binary16无穷。
    std::uint16_t half_bits(float);
    std::pair<asset::Vec3, asset::Vec4> qtangent(std::uint32_t);
    /// @brief 表面头声明的来源空间范围，解码校验和视图筛选共用同一误差上限。
    struct SurfaceBounds {
        std::array<double, 3> center{}, extent{};
        double max_extent = 0;
        double tolerance(std::size_t axis) const;
    };
    bool surface_bounds(ByteSpan, const RecordLayout &, SurfaceBounds &, diagnostics::Failure &);
    bool decode_surface(ByteSpan header,
        const RecordLayout &layout,
        const MeshletEvidenceLayout &meshlet,
        ByteSpan buffer,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /** @brief 解压基础或已选细分级的原 meshlet 索引；子级索引相对于本级首顶点。 */
    bool decode_meshlet_triangles(ByteSpan buffer,
        const MeshletEvidenceLayout &layout,
        std::size_t lookup_offset,
        std::size_t position_offset,
        std::size_t table_offset,
        std::size_t index_offset,
        std::size_t bitstream,
        std::size_t first_table,
        std::size_t tables,
        std::size_t first_face,
        std::size_t faces,
        std::size_t vertices,
        std::vector<std::array<std::uint32_t, 3>> &triangles,
        diagnostics::Failure &failure,
        std::stop_token stop);
    /** @brief 解析通过 XModel LOD 绑定核验的首级子表及中性顶点通道。 */
    bool decode_subdivision(ByteSpan header,
        const ModelLayouts &layouts,
        ByteSpan buffer,
        ByteSpan child,
        const std::array<ByteSpan, 4> &streams,
        asset::SurfaceSubdivision &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
    /**
     * @brief 核验原始八桶蒙皮并解码已证实的邻点重建与普通 DQ 帧因子。
     * @param[out] deformation_factors 成功时保存 0x1403 原 +0x7c / +0x38 字节；其他标志为空。
     * @note 帧通道独立于原始顶点及权重，预览准备与 CAST 近似由各自调用方判断。
     */
    bool complex_skin(ByteSpan,
        const RecordLayout &layout,
        std::size_t meshlet_stride,
        ByteSpan,
        const asset::SkeletonData &skeleton,
        std::optional<std::vector<std::uint16_t>> &auxiliary,
        std::optional<serialization::Binary> &deformation_factors,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop);
    bool skin_deformation_restriction(ByteSpan header,
        const RecordLayout &layout,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 为已绑定的曲面读取执行器选用的非因子帧重建流，按原顶点顺序保存邻接。
    bool attach_frame_rebuild(ByteSpan header,
        const RecordLayout &layout,
        ByteSpan geometry,
        asset::SkinWeights &skin,
        diagnostics::Failure &failure,
        std::stop_token stop);
    bool rigid_skin(ByteSpan,
        const IndexEvidenceLayout &layout,
        ByteSpan,
        std::size_t bones,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 从静态实例缓冲读取自可见度，保留原始编码及通道来源。
    bool instance_visibility(ByteSpan header,
        const RecordLayout &layout,
        ByteSpan buffer,
        std::size_t vertices,
        NativeVertexInputs &output,
        diagnostics::Failure &failure);
    bool vertex_inputs(ByteSpan header,
        const RecordLayout &layout,
        ByteSpan buffer,
        std::size_t vertices,
        NativeVertexInputs &operation_output,
        diagnostics::Failure &operation_failure);
    bool source_indices(ByteSpan header,
        const IndexEvidenceLayout &layout,
        ByteSpan buffer,
        const asset::MeshData &,
        const IndexOrigin &origin,
        SourceIndices &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /// @brief 借用源索引冻结的布局，早期 ff25.mesh/1 使用其原固定坐标。
    const IndexEvidenceLayout &index_layout(const ParsedIndices &);
    /// @brief 借用私有载荷保存的字段坐标；未解析的索引不改变其原始顶点通道的来源。
    const IndexEvidenceLayout &index_layout(const SourceIndices &);
    /// @brief 早期 ff25.mesh/1 归档固定的源坐标，用于解码旧载荷。
    const IndexEvidenceLayout &legacy_index_layout();
    /// @brief 按归档实际采用的布局重读曲面量化及 MAYHEM 字段。
    const SurfaceEvidenceOffsets &surface_evidence_offsets(const IndexEvidenceLayout &);
    /// @brief 从当前读取绑定的结构冻结几何验证及材质重读所需坐标。
    IndexEvidenceLayout index_layout(const ModelLayouts &);
    bool validate_source_indices(const ParsedIndices &, const asset::MeshData &, diagnostics::Failure &);
    /// @brief 核验原生通道的实际状态、原始范围与已解码数值，不执行预览重投影。
    bool validate_native_vertices(
        const NativeVertexInputs &, const IndexEvidenceLayout &, std::size_t vertices, diagnostics::Failure &failure);
    /// @brief 完整读取 ff25.mesh/1 私有记录，失败不发布部分通道或索引。
    bool read_mesh_snapshot(const asset::ProviderPayload &, MeshSnapshot &, diagnostics::Failure &);
} // namespace qcodex::asset_readers::ff25::native::geometry
