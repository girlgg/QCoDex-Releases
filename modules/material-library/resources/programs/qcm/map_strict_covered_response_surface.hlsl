// Local/Ready/Direct/Side response with independent strict Alpha companion.
SurfaceLitAttributes evaluate_material(Surface s) {
    float2 uv = qcm_material_uv_ordered(s.uv, params.l0_uv.xy,
        qcm_map_half2((params.l0_words.z >> 22u) << 5u).x, params.l0_uv.zw,
        qcm_map_half2(params.l0_r89.w),
        float2(float((params.l0_r86.x >> 16u) & 255u), float(params.l0_r86.x >> 24u)),
        params.l0_atlas_phase, qcm_map_layer_bit(params.l0_words.y, 30u));
    return qcm_map_base_response(s, uv, false, true, true);
}
uint evaluate_coverage(Surface s) {
    float2 vertex_uv = qcm_map_layer_static_uv(s.center_uv, params.l0_uv, params.l0_words);
    float2 uv = qcm_map_post_vertex_uv(vertex_uv, params.l0_words, params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    float2 dx = ddx_fine(uv) * params.coverage_derivative_scale;
    float2 dy = ddy_fine(uv) * params.coverage_derivative_scale;
    float scalar = qcm_map_replicated_coverage_scalar(s.center_color, params.l0_words,
        params.prefix_words, params.preview_coverage_fade);
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 4u); ++i) {
        float2 offset = engine_sample_offset(count, i);
        float red = sample_l0_coverage_mask_grad(uv + offset.x * dx + offset.y * dy, dx, dy).r;
        if (red * scalar > 0.5019608139991751) mask |= 1u << i;
    }
    return mask;
}
EngineFragmentOutput encoded_ready_fragment(VertexOutputDual input,
    bool front : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface_dual_at_sample(input, front, sample_index);
    SurfaceLitAttributes a = evaluate_material(s);
    uint coverage = evaluate_coverage(s), current_sample = coverage & (1u << sample_index);
    if (current_sample == 0u || !a.material_valid) discard;
    float mode = frame.environment.w;
    float3 colour = 0.0;
    if (mode >= 1.0 && mode <= 6.0) colour = engine_debug(s, a, mode);
    else if ((params.prefix_words.y & (1u << 22u)) != 0u && a.side.amount == 0.0 && a.side.retro_gain == 0.0)
        colour = qcm_material_ready_shade(s, a);
    // Live numeric Side/retro stays in its shared response; MFP shape is not Side RGB.
    else colour = engine_shade(s, a, false);
    EngineFragmentOutput output;
    output.surface_id = engine_material_visibility();
    output.color = float4(engine_highlight(colour), 1.0); output.coverage = current_sample; return output;
}
