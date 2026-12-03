/** @brief 在初始相位读取烟羽原始颜色、覆盖度与工作台场景深度。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float2 noise = sample_distortion_noise(uv * 2.0).rg;
    const float distortion = noise.r * noise.g * params.distortion;
    // 时间为零时，原生交叉淡化完整选择相位 0.5 的样本。
    const float2 sample_uv = uv + float2(-0.04, 0.06) * 0.25 + distortion * 0.5;
    const float4 smoke = sample_smoke(sample_uv);

    const float depth_fade = smoke_scene_fade(surface, engine_view_depth(surface.world_position));
    const float2 uv_fade = smoke_uv_fade(uv);

    UnlitAttributes result;
    result.opacity = saturate(smoke.a * params.opacity * depth_fade * uv_fade.x * uv_fade.y);
    result.color = pow(max(smoke.rgb, 0.0), params.rgb_exponent) * params.tint * result.opacity;
    return result;
}
