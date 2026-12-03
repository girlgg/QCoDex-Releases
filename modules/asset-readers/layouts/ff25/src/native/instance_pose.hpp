#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/transport.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/serialization/binary.hpp>
namespace qcodex::asset_readers::ff25::native::instance_pose {
    /// @brief 静态实例私有证据的完整格式和适配器身份。
    struct PlacementSourceIdentity {
        std::string adapter_revision, family, format_version, provider;
    };
    /// @brief 原始集合与模型槽声明；行保持来源字节，index 与 model_slot 分别索引 World 的两张表。
    struct PlacementCollection {
        std::uint32_t index = 0, model_slot = 0;
        serialization::Binary row, model_row;
        /// @brief kind4实际选择的12B ambient集合行；其余kind为空，不代造实例范围。
        serialization::Binary ambient_row;
    };
    /** @brief kind2 的已绑定 procedural 来源；index为96B表行，indirection_index为2B表行。 */
    struct ProceduralPlacement {
        std::uint32_t index = 0, indirection_index = 0;
        serialization::Binary indirection, row;
    };
    /** @brief kind1已绑定的spline实例及实际使用的全局原始区间；不包含运行时生成页。 */
    struct SplinePlacement {
        std::uint32_t index = 0, indirection_index = 0, first_segment = 0;
        serialization::Binary indirection, row, bounds, segments;
        /// @brief 四个4B全局值的原始偏移，依次用于轴向原点、统一缩放及两个横向偏移。
        std::array<std::uint32_t, 4> global_offsets{};
        serialization::Binary global_values;
        /// @brief +22032起216B原始系数；不从几何结果逆推量化范围。
        serialization::Binary global_coefficients;
        /// @brief 实际启用固定角度分支时使用的16B原始行，否则为空。
        serialization::Binary reference_angles;
    };
    /// @brief ff25.placement/2 实例证据；完整键及原始姿态、集合和模型槽共同保留实际选择链。
    /// @note pose 为24B或32B原始记录，位置同为int32/4096；32B ambient缩放保留原始float。
    struct PlacementSnapshot {
        PlacementSourceIdentity identity;
        std::uint64_t model_key = 0;
        serialization::Binary pose;
        std::uint32_t source_index = 0;
        std::uint64_t world_key = 0;
        PlacementCollection collection;
        std::optional<ProceduralPlacement> procedural;
        std::optional<SplinePlacement> spline;
    };
    /// @brief 解码当前提供方/格式/版本，完整核验后才发布记录；不解释 pose 的坐标语义。
    bool read_placement(const asset::ProviderPayload &, PlacementSnapshot &, diagnostics::Failure &);
    bool transform(fastfile::ByteSpan,
        std::optional<asset::SceneTransform> &operation_output,
        diagnostics::Failure &operation_failure);
    bool source_basis(
        fastfile::ByteSpan, std::array<asset::Vec4, 4> &operation_output, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::instance_pose
