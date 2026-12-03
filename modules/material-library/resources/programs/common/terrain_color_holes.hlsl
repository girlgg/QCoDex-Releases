// 已核验的源遮罩以线性 Clamp 过滤。红通道有非零值的源像素从地表裁切。
UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result;
    result.color = sample_color(surface.uv).rgb;
    float2 mask_uv = surface.uv * params.mask_uv.xy + params.mask_uv.zw;
    result.opacity = sample_hole_mask(mask_uv).r == 0.0 ? 1.0 : 0.0;
    return result;
}
