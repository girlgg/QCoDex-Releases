/** @brief 在初始相位读取原始流向、主图、细节噪声与颜色掩码。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float2 flow = sample_distortion_noise(uv).rg + params.flow_bias;
    const float fade = saturate((1.0 - uv.y) * 5.00000048);
    const float2 displacement = float2(-0.0600000024 * flow.x, 0.2 * (0.1 - 0.3 * flow.y)) * fade;
    const float4 smoke = sample_smoke(uv + 0.5 * displacement);

    const float2 detail = smoke.rg + float2((uv.x + 0.1 * uv.y) * 35.0, uv.y * uv.y * 5.0);
    const float noise = 0.75 + 0.5 * (sample_detail_noise(detail).g + sample_detail_noise(0.5 * detail).r);
    const float3 accent = saturate(sample_detail_mask(uv * params.detail_uv.xy + params.detail_uv.zw).rgb) * noise;
    const float3 color = smoke.rgb * (1.0 + accent * accent * float3(0.533276379, 0.102241732, 0.124771819));

    // 该排列按不透明场景的绝对视深衰减，初始烟羽覆盖度来自原始 Alpha 的平方。
    const float2 uv_fade = smoke_uv_fade(uv);
    UnlitAttributes result;
    result.opacity = saturate(smoke.a * smoke.a * params.opacity * smoke_scene_fade(surface, 0.0) *
        uv_fade.x * uv_fade.y);
    result.color = pow(max(color, 0.0), params.rgb_exponent) * params.tint * result.opacity;
    return result;
}
