UnlitAttributes evaluate_material(Surface surface) {
    float2 uv = (surface.uv + params.uv_offset) * params.uv_scale;
    float4 mask = sample_coverage_mask(uv);
    UnlitAttributes result;
    result.color = saturate(params.tint * (params.texture_color != 0 ? mask.rgb : 1.0));
    result.opacity = saturate(mask.a * params.opacity);
    return result;
}
