#pragma once
#include "material_program_inputs.hpp"
#include "material_profiles.hpp"
namespace qcodex::asset_readers::ff24::native::rules {
    bool eye_configuration(const Input &,
        const MaterialTechnique &technique,
        MaterialEyeConfiguration &operation_output,
        RuleFailure &operation_failure);
    /// @brief 解析已证零通道分支的基础配置；实际无动画模型条件由实例绑定核验。
    bool channel_atlas_configuration(const Input &,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure);
    /// @brief 解析 FF24 RTT 来源的已证局部数学；真实帧、实例与 s7 状态缺失时仍禁止实例发布。
    bool watch_rtt_configuration(const Input &,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure);
    bool transmission_configuration(const Input &,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure);
    bool premultiplied_configuration(const Input &,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure);
    bool transparent_configuration(const Input &,
        const MaterialTechnique &technique,
        const TransparentProgram &,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure);
} // namespace qcodex::asset_readers::ff24::native::rules
