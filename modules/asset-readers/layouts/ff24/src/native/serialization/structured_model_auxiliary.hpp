#pragma once
#include "structured_layouts.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    /// @brief 骨骼快照的数组顺序独立于原生消费顺序，名称对应同一份盘面声明。
    inline constexpr std::string_view dynamic_bone_arrays[] = {
        "rows", "payload_20", "payload_30", "payload_40", "payload_50"};
    inline constexpr std::string_view dynamic_bone_curve_slots[] = {
        "curve_0", "curve_1", "curve_2", "curve_3", "curve_4", "curve_5"};
    inline constexpr std::string_view procedural_bone_arrays[] = {
        "rules", "secondary_rows", "identifiers", "auxiliary_keys"};
    inline constexpr std::string_view procedural_response_slots[] = {
        "channel_0", "channel_1", "channel_2", "channel_3", "channel_4", "channel_5"};
    inline constexpr std::string_view cloth_arrays[] = {"tag0", "binding_sets", "text_rows", "terminal_rows"};

    /// @brief 已知的程序骨骼参数译码方式，选择值由来源布局声明。
    enum class ProceduralParameter {
        position_mix,
        rotation_mix,
        aim,
        distance_position,
        distance_rotation,
        response,
        opaque
    };
    /// @brief 根据当前选中的结构识别已核验的参数组。
    ProceduralParameter procedural_parameter(const StructuredRecord *record);
    /// @brief 验证模型、审计和原始页共用的骨骼与曲线声明。
    bool validate_model_auxiliary_layouts(const StructuredRecord *procedural,
        const StructuredRecord *dynamic,
        const StructuredRecord *curve,
        const StructuredRecord *cloth,
        diagnostics::Failure &failure);
}
