/** @brief 从原始烟羽流动、噪声与颜色表准备初始相位的局部加法辐亮度。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float phase = sample_phase_noise(uv * 0.3).b * params.flow_rate;
    const float first_phase = frac(phase);
    const float second_phase = frac(phase + 0.5);
    const float2 motion = uv * params.flow_bias;
    const float2 flow = lerp(sample_flow_map(uv + first_phase * motion).rg,
        sample_flow_map(uv + second_phase * motion).rg, abs(1.0 - 2.0 * first_phase));
    const float2 detail_uv = 0.25 * flow + float2((uv.x + uv.y * 0.1) * 35.0, uv.y * uv.y * 5.0);
    const float noise = 0.5 * (sample_noise(detail_uv).g + sample_noise(detail_uv * 0.5).r);
    const float intensity = flow.r * flow.r * 0.4 * params.effect.a * noise;
    const float3 color = sample_palette(float2(intensity, 0.172)).rgb;
    const float scaled_intensity = intensity * 10000.0;
    const float square_intensity = scaled_intensity * scaled_intensity;
    const float energy = square_intensity * square_intensity * asfloat(0x33738a69u);

    UnlitAttributes result;
    result.color = color * color * params.effect.rgb * energy * params.strength * params.radiance_scale *
        saturate(params.opacity * flow.r);
    result.opacity = 0.0;
    return result;
}
