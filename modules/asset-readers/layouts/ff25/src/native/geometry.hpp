#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "fastfile/transport.hpp"
#include "geometry_evidence.hpp"
#include <qcodex/asset/model.hpp>
#include <bit>

namespace qcodex::asset_readers::ff25::native::geometry {
    using fastfile::Bytes;
    using fastfile::ByteSpan;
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
    bool decode_surface(ByteSpan header,
        ByteSpan buffer,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /**
     * @brief 核验原始八桶蒙皮；0x1403 的 half2 形变因子只保留为受限参考姿态来源。
     * @param[out] deformation_factors 成功时保存原 +0x7c / +0x38 字节；其他已支持标志为空。
     * @note 因子不改写原始 P/N/T 或权重，也不授予动画、动态法线或蒙皮导出能力。
     */
    bool complex_skin(ByteSpan,
        ByteSpan,
        std::size_t bones,
        std::optional<std::vector<std::uint16_t>> &auxiliary,
        std::optional<serialization::Binary> &deformation_factors,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure);
    bool skin_deformation_restriction(ByteSpan header,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure);
    bool rigid_skin(ByteSpan,
        ByteSpan,
        std::size_t bones,
        std::optional<asset::SkinWeights> &operation_output,
        diagnostics::Failure &operation_failure);
    bool vertex_inputs(ByteSpan header,
        ByteSpan buffer,
        std::size_t vertices,
        NativeVertexInputs &operation_output,
        diagnostics::Failure &operation_failure);
    bool source_indices(ByteSpan header,
        ByteSpan buffer,
        const asset::MeshData &,
        const IndexOrigin &origin,
        SourceIndices &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool validate_source_indices(const ParsedIndices &, const asset::MeshData &, diagnostics::Failure &);
    /// @brief 核验原生通道的实际状态、原始范围与已解码数值，不执行预览重投影。
    bool validate_native_vertices(const NativeVertexInputs &, std::size_t vertices, diagnostics::Failure &failure);
    /// @brief 完整读取 ff25.mesh/1 私有记录，失败不发布部分通道或索引。
    bool read_mesh_snapshot(const asset::ProviderPayload &, MeshSnapshot &, diagnostics::Failure &);
} // namespace qcodex::asset_readers::ff25::native::geometry
