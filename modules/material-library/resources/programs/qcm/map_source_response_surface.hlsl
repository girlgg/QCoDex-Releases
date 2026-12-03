// Paired main/pre source interface. Fade is an operand, never a mother selector.
qcm_map_source_varyings map_source_response_vertex(qcm_map_source_input input) {
    return qcm_map_source_vertex(input, params.l0_words, params.l0_uv, params.prefix_words, params.preview_coverage_fade);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    float2 uv = qcm_material_uv_ordered(s.uv, params.l0_uv.xy,
        qcm_map_half2((params.l0_words.z >> 22u) << 5u).x, params.l0_uv.zw,
        qcm_map_half2(params.l0_r89.w),
        float2(float((params.l0_r86.x >> 16u) & 255u), float(params.l0_r86.x >> 24u)),
        params.l0_atlas_phase, qcm_map_layer_bit(params.l0_words.y, 30u));
    return qcm_map_base_response(s, uv, true, true, true);
}
uint evaluate_coverage(Surface s) {
    float2 uv = qcm_map_post_vertex_uv(s.material_values[2].xy, params.l0_words,
        params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    float2 dx = ddx_fine(uv) * params.coverage_derivative_scale;
    float2 dy = ddy_fine(uv) * params.coverage_derivative_scale;
    float2 sx = dx * params.coverage_width, sy = dy * params.coverage_width;
    float width = max(sqrt(max(dot(sx, sx), dot(sy, sy))), 0.000001);
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 4u); ++i) {
        float2 offset = engine_sample_offset(count, i);
        float red = sample_l0_coverage_mask_grad(uv + offset.x * dx + offset.y * dy, dx, dy).r;
        if (qcm_map_smooth_coverage(red, width) * s.material_values[2].z > 0.5019608139991751) mask |= 1u << i;
    }
    return mask;
}
float3 source_response_environment(Surface s, SurfaceLitAttributes a) {
    if (frame.environment.y <= 0.0) return float3(0.0, 0.0, 0.0);
    float3 f0 = surface_lit_f0(a);
    float energy = 1.0 - max(f0.x, max(f0.y, f0.z));
    float3 first = a.direct_back_transmission * energy;
    float3 incoming = sh_irradiance(-normalize(a.normal)) * frame.environment.y;
    return first * incoming;
}
EngineFragmentOutput map_source_response_fragment(qcm_map_source_varyings input, bool front : SV_IsFrontFace) {
    Surface s = qcm_map_source_surface(input, front);
    EngineFragmentOutput output;
    output.surface_id = engine_material_visibility();
    if (s.material_values[2].w != 1.0) {
        output.color = float4(1, 0, 1, 1); output.coverage = 0xffffffffu; return output;
    }
    SurfaceLitAttributes a = evaluate_material(s);
    uint mask = evaluate_coverage(s);
    if (mask == 0u) discard;
    float mode = frame.environment.w;
    float3 colour = 0.0;
    if (mode >= 1.0 && mode <= 6.0) colour = engine_debug(s, a, mode);
    else colour = engine_shade(s, a, false) + source_response_environment(s, a);
    output.color = float4(engine_highlight(colour), 1.0); output.coverage = mask; return output;
}
float4 map_source_response_wire(qcm_map_source_varyings input) : SV_Target0 {
    if (input.valid != 1u) return float4(1, 0, 1, 1);
    return float4(engine_highlight(float3(0.08, 0.08, 0.08)), 1.0);
}
