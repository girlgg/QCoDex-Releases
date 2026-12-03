/** @brief 计算初始时刻原始烟羽流动图、局部着色和深度覆盖。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float phase = sample_noise(uv * 0.3).b * params.flow_rate;
    const float2 motion = uv * params.flow_bias;
    const float first_phase = frac(phase);
    const float second_phase = frac(phase + 0.5);
    const float4 flow = lerp(sample_flow_atlas(uv + first_phase * motion),
        sample_flow_atlas(uv + second_phase * motion), abs(1.0 - 2.0 * first_phase));

    const float2 detail = flow.rg + float2((uv.x + uv.y * 0.1) * 35.0, uv.y * uv.y * 5.0);
    const float noise = 0.75 + 0.5 * (sample_noise(detail).g + sample_noise(detail * 0.5).r);
    const float3 accent = saturate(sample_detail_mask(uv * params.detail_uv.xy + params.detail_uv.zw).rgb) * noise;
    const float mask = flow[params.mask_channel];
    const float3 tint = params.tint * pow(mask, params.tint_exponent);
    const float3 detail_color = accent * accent * mask * params.detail_color;

    const float2 uv_fade = smoke_uv_fade(uv);
    const float coverage = params.opacity * flow.a * uv_fade.x * uv_fade.y * smoke_scene_fade(surface, 0.0);
    UnlitAttributes result;
    result.opacity = saturate(coverage * coverage);
    result.color = (tint + detail_color) * result.opacity;
    return result;
}
