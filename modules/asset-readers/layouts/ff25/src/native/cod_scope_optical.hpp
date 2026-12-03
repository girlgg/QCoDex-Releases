#pragma once
#include "cod_program_inputs.hpp"
#include "material_bindings.hpp"

namespace qcodex::asset_readers::ff25::native {
    /// @brief 已核验902b光学生产者；只授信同源PS/VS及两份文件图像，不授信运行时输入或后续pass。
    const CodNativeProgram &cod_scope_optical_native();
    /**
     * @brief 核对已选 technique 的实际 PSO 状态与完整格式变体表，限定固定三附件 / 四采样执行域。
     * @param[in] technique 已由当前选择链确定的技术记录，不扫描其他候选或按材质键授信。
     * @param[in] state 同一技术记录通过公共原生解码器得到的状态，借用期间不变。
     * @param[out] failure 不满足已证执行域或选择来源缺失的具体原因。
     * @return 全部有效变体均符合固定合同且原状态匹配时返回 true。
     * @note 不读取 header+60 的指针数值作变体，不据此准备原生帧或设置 ready。
     */
    bool qualify_scope_optical_pass(
        const material_evidence::Technique &technique, const NativePassState &state, MaterialError &failure);
    /// @brief 902b固定packet+40/+44的文件图像读取，不替代原s8或scene descriptor relocation。
    const CodProgramImages &cod_scope_optical_images();
    /// @brief 902b没有文件常量参数；frame/vertex参数保持未准备默认值，来源准备须独立报告缺失。
    const MaterialParameters &cod_scope_optical_parameters();
} // namespace qcodex::asset_readers::ff25::native
