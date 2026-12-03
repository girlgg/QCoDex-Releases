// Shared recovered finite local-light kernels. No packet, descriptor, lamp-width,
// scene/runtime default or completed-lighting input is interpreted here.
// Native material math and the workbench light measure stay separate.

float qcm_native_pow5_bits(float x) {
    if (x <= 0.0) {
        return 0.0;
    }
    // PS93 M15407-15423: separate multiply/add and truncating signed cast.
    // Zero/negative endpoints keep the original finite zero preview policy;
    // no native fptosi claim is made outside the signed-integer domain.
    precise float exponent_bits = float(asint(x)) * 5.0 - 4261169664.0;
    return saturate(asfloat(int(exponent_bits)));
}

float qcm_native_distribution(float roughness, float nh_squared, float nv, float nl_absolute) {
    precise float r = max(roughness, asfloat(0x3cf5c28fu));
    precise float square = r * r;
    precise float fourth = square * square;
    precise float denominator = fourth * nh_squared + (1.0 - nh_squared);
    precise float inverse_fourth = 1.0 - fourth;
    precise float view_term = sqrt((nv * nv) * inverse_fourth + fourth) * nl_absolute;
    precise float light_term = sqrt((nl_absolute * nl_absolute) * inverse_fourth + fourth) * nv;
    precise float visibility = light_term + view_term;
    precise float denominator_squared = denominator * denominator;
    precise float combined = max((visibility * 2.0) * denominator_squared, asfloat(0x00800000u));
    return min((1.0 / combined) * fourth, 65504.0);
}

/** @brief 将已经求得的角度透射与剩余光能按原生覆盖权重合成。
 * @param angular_transmission 已完成调用方角度幂运算的逐通道透射。
 * @param remaining_energy 调用方保留自身光能与掠射项乘法顺序后的系数。
 * @param coverage 原生组覆盖权重；此处不添加饱和或重新解释组顺序。
 * @note 只拥有有限输入的共同乘减加计算，不推断组间幂次、照明或来源控制位。
 */
float3 qcm_native_transmission_transfer(float3 angular_transmission, float remaining_energy, float coverage) {
    precise float3 transmitted = angular_transmission * remaining_energy;
    precise float3 delta = transmitted - 1.0;
    return delta * coverage + 1.0;
}

/** @brief 粗糙漫反射的共同标量分量；调用方分别保留自身乘除及最终求和顺序。 */
struct qcm_NativeRoughDiffuseTerms {
    float square;
    float fit;
    float numerator;
    float denominator;
};
qcm_NativeRoughDiffuseTerms qcm_native_rough_diffuse_terms(float roughness,float cosine) {
    precise float square=roughness*roughness;
    precise float fit=max(1.25-1.600000023841858*roughness,
        0.550000011920929-0.20000000298023224*roughness);
    precise float numerator=min(4.0*square,1.0)+cosine;
    precise float denominator=cosine+0.02500000037252903;
    qcm_NativeRoughDiffuseTerms result={square,fit,numerator,denominator};
    return result;
}
/** @brief 原几何法线导数与粗糙度四次方的标量核；光栅尺度由所属调用方明确提供。
 * @note 不解释原帧常量；ray 调用方不调用屏幕导数核。
 */
float qcm_native_geometric_variance(float3 n,float derivative_scale) {
    precise float scale=derivative_scale*asfloat(0x3eb504f3u);
    precise float3 coarse_x=ddx_coarse(n);
    precise float3 coarse_y=ddy_coarse(n);
    precise float3 extent=abs(coarse_y)+abs(coarse_x);
    precise float3 delta=extent*scale;
    precise float3 shifted=delta+n;
    precise float cosine_numerator=dot(n,delta)+1.0;
    precise float length_squared=max(dot(shifted,shifted),asfloat(0x00800000u));
    precise float cosine=saturate(rsqrt(length_squared)*cosine_numerator);
    return (1.0-cosine)*asfloat(0x3c5e5bd8u);
}
/** @brief 将已求得几何方差与粗糙度四次方按原序组合；不重排方差前的导数求值。 */
float qcm_native_filtered_roughness(float variance,float roughness) {
    precise float roughness_squared=roughness*roughness;
    precise float filtered_fourth=max(variance+roughness_squared*roughness_squared,0.0);
    return exp2(log2(filtered_fourth)*0.25);
}
