#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/transport.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/serialization/binary.hpp>
namespace qcodex::asset_readers::ff25::native {
    struct FeatureRecord;
}
namespace qcodex::asset_readers::ff25::native::instance_pose {
    /// @brief 用来源平移和 XYZW 单位四元数构造列主序刚体变换。
    bool rigid_transform(const asset::Vec3 &, const asset::Vec4 &, asset::SceneTransform &, diagnostics::Failure &);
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
        /// @brief 由全局表布局定位的 216 字节原始系数；不从几何结果逆推量化范围。
        serialization::Binary global_coefficients;
        /// @brief 实际启用固定角度分支时使用的16B原始行，否则为空。
        serialization::Binary reference_angles;
    };
    /// @brief ff25.placement/2 实例证据；完整键及原始姿态、集合和模型槽共同保留实际选择链。
    /// @note 普通姿态为 24 字节，环境姿态为 28 或 32 字节。位置同为 int32/4096，环境缩放保留原始 float。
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
    /// @brief 源姿态在快照内的坐标和量化参数，单位由原文件声明决定。
    struct PoseCoordinates {
        std::uint32_t size = 0, translation = 0, orientation = 0, scale = 0, scale_width = 0;
        std::uint32_t position_divisor = 0, orientation_divisor = 0;
        bool operator==(const PoseCoordinates &) const = default;
    };
    /// @brief 保存样条原选择字、全局表和子记录的已选布局，供后续冻结来源核验。
    struct SplineCoordinates {
        std::uint32_t row_size = 0, index_stride = 0, bounds_size = 0, segment_stride = 0;
        std::uint32_t origin_word = 0, scale_word = 0, horizontal_word = 0, segment_word = 0;
        std::uint32_t origin_base = 0, scale_base = 0, horizontal_base = 0, vertical_base = 0;
        std::uint32_t segment_start_mask = 0, segment_count_shift = 0, segment_count_mask = 0, reserved_shift = 0;
        std::uint32_t origin_mask = 0, scale_shift = 0, horizontal_shift = 0, horizontal_mask = 0;
        std::uint32_t vertical_shift = 0, vertical_mask = 0, fixed_angle_mask = 0, coefficients_size = 0;
        bool operator==(const SplineCoordinates &) const = default;
    };
    /// @brief 读取原静态集合、引用和姿态所需的冻结坐标，随扩大布局的原始快照保留。
    struct PlacementCoordinates {
        PoseCoordinates pose;
        std::uint32_t collection_size = 0, collection_kind = 0, model_index = 0, first = 0, count = 0;
        std::uint32_t model_size = 0, model_key_slot = 0, model_flags = 0, spline_mask = 0;
        std::uint32_t ambient_size = 0, ambient_first = 0, ambient_count = 0;
        std::uint16_t ordinary_kind = 0, spline_kind = 0, procedural_kind = 0, ambient_kind = 0, alternate_kind = 0;
        std::uint32_t procedural_size = 0, procedural_index_stride = 0;
        std::optional<SplineCoordinates> spline;
        bool operator==(const PlacementCoordinates &) const = default;
    };
    /// @brief 写出原始姿态字节和解析它们所需的来源坐标，保留旧归档的有效编码。
    bool retain_placement(
        const PlacementSnapshot &, const FeatureRecord &draw, asset::ProviderPayload &, diagnostics::Failure &);
    /// @brief 解码当前提供方/格式/版本，完整核验后才发布记录；不解释 pose 的坐标语义。
    bool read_placement(const asset::ProviderPayload &,
        PlacementSnapshot &,
        diagnostics::Failure &,
        PoseCoordinates *pose_layout = nullptr);
    bool transform(fastfile::ByteSpan,
        std::optional<asset::SceneTransform> &operation_output,
        diagnostics::Failure &operation_failure);
    /// @brief 按当前 FastFile 的冻结姿态声明读出仿射变换，零缩放发布空值。
    bool transform(fastfile::ByteSpan,
        const FeatureRecord &,
        std::optional<asset::SceneTransform> &output,
        diagnostics::Failure &failure);
    /// @brief 使用归档随原始姿态保存的坐标解码仿射变换。
    bool transform(fastfile::ByteSpan,
        const PoseCoordinates &,
        std::optional<asset::SceneTransform> &output,
        diagnostics::Failure &failure);
    bool source_basis(fastfile::ByteSpan,
        const PoseCoordinates &,
        std::array<asset::Vec4, 4> &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::instance_pose
