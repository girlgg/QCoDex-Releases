/** @brief 原生初相位的 UV 变形、通道覆盖及局部辐亮度，输出预乘颜色。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float2 tiled = uv * params.uv_scale;
    const float2 noise_uv = lerp(tiled, sample_distortion(tiled).rg, params.noise_warp);
    const float coverage = pow(dot(sample_coverage(noise_uv), params.coverage_channels), params.coverage_exponent);
    const float shape = pow(sample_shape(uv).g, 0.8);
    const float2 edge_uv = lerp(uv, sample_distortion(uv).rg, params.edge_warp);
    const float edge = sample_edge(edge_uv).r;

    UnlitAttributes result;
    result.opacity = saturate(coverage * shape * edge) * params.sky_fade;
    result.color = params.local_strength * coverage * saturate(coverage) * result.opacity;
    return result;
}
