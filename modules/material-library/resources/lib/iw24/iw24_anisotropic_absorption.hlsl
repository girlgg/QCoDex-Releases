// requires: iw24_anisotropic_primary
/** @brief PS0251 自身两套方向、光滑度及 RGB lobe 组合；不承载运行期程序选择器。 */
struct iw24_DualAnisotropicAbsorptionAttributes {
    /// @brief 自身已核颜色、法线、覆盖和光学值；不承载原生实体或 frame 行。
    iw24_PackedLitAttributes surface;
    /// @brief 在真实参考 TBN 内保留两次归一化的方向；不对退化输入补轴。
    float3 shifted_direction;
    float3 unshifted_direction;
    /// @brief 原 C37.x 与 R52.B 相乘后的饱和值。
    float anisotropy;
    /// @brief 两套原始光滑度分别饱和；不混成一套粗糙度。
    float shifted_smoothness;
    float unshifted_smoothness;
    /// @brief 原 C38 RGB 与其 w*Cd 的组合；提供方当前只资格准入原 w=0。
    float3 lobe_colour;
};
/** @brief 按 PS0251 的原 C37/C38 和实际 R52 样本解释局部方向与两套 lobe。
 * @note C38.w 的原乘加仍保留；提供方当前资格排除它的非零 native frame 颜色路径。
 */
void iw24_dual_anisotropic_inputs(inout iw24_DualAnisotropicAbsorptionAttributes a,
    float4 sampled,uint4 anisotropy_words,uint4 colour_words,float3 tangent,float3 bitangent){
    float3 direction=iw24_anisotropic_tangent_direction(sampled,tangent,bitangent);
    precise float amount=asfloat(anisotropy_words.y)*sampled.a;
    precise float shifted=amount+asfloat(anisotropy_words.w);
    a.shifted_direction=iw24_anisotropic_normal_bias(direction,shifted,a.surface.normal);
    a.unshifted_direction=iw24_anisotropic_normal_bias(direction,amount,a.surface.normal);
    a.anisotropy=saturate(asfloat(anisotropy_words.x)*sampled.b);
    a.unshifted_smoothness=saturate(a.surface.smoothness);
    a.shifted_smoothness=saturate(asfloat(anisotropy_words.z)*a.surface.smoothness);
    precise float3 weighted=asfloat(colour_words.w)*iw24_077_diffuse(a.surface);
    a.lobe_colour=asfloat(colour_words.xyz)+weighted;
}
/** @brief 原 DV1 先乘各自 RGB 系数，再加 DV2；不将两个完整前向响应分开相加。 */
float3 iw24_dual_anisotropic_dv(iw24_DualAnisotropicAbsorptionAttributes a,
    float nh_squared,float3 half_vector,float nv,float nl_absolute){
    float first=iw24_anisotropic_dv(a.shifted_smoothness,nh_squared,
        dot(a.shifted_direction,half_vector),nv,nl_absolute,a.anisotropy);
    float second=iw24_anisotropic_dv(a.unshifted_smoothness,nh_squared,
        dot(a.unshifted_direction,half_vector),nv,nl_absolute,a.anisotropy);
    precise float3 colour=first*a.lobe_colour;
    return second+colour;
}
