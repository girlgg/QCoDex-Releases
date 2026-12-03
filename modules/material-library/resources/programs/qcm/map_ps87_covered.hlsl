// The same original colour shader consumes the complete ordered carrier.
// Its F36/5660 companion retains independent smooth distance-field coverage.
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_ps87_layers_result folded = qcm_ps87_layers_fold(s);
    if (!folded.valid) {return qcm_ps87_reference_invalid(s);}
    return qcm_ps87_projection_attributes(s,folded.carrier,params.prefix_words);
}

uint evaluate_coverage(Surface s) {
    precise float2 vertex_uv = qcm_map_layer_static_uv(s.uv_layers[0], params.l0_uv, params.constant_registers[85]);
    precise float2 uv = qcm_map_post_vertex_uv(vertex_uv, params.constant_registers[85],
        params.constant_registers[86], params.constant_registers[89], params.l0_atlas_phase);
    // Derivatives precede the scalar-dependent sampling loop. Width and the
    // finite floor are isolated preview policy, not native scene constants.
    precise float2 dx = ddx_fine(uv) * params.coverage_derivative_scale;
    precise float2 dy = ddy_fine(uv) * params.coverage_derivative_scale;
    precise float2 sx = dx * params.coverage_width;
    precise float2 sy = dy * params.coverage_width;
    precise float width = max(sqrt(max(dot(sx, sx), dot(sy, sy))), 0.000001);
    precise float scalar = qcm_map_replicated_coverage_scalar(s.color, params.constant_registers[85],
        params.prefix_words, params.preview_coverage_fade);
    uint count = max(frame.light_count.z, 1u);
    uint mask = 0u;
    for (uint i = 0u; i < min(count, 4u); i += 1u) {
        precise float2 offset = engine_sample_offset(count, i);
        precise float red = sample_l0_coverage_mask(uv + offset.x * dx + offset.y * dy).r;
        if (qcm_map_smooth_coverage(red, width) * scalar > 0.5019608139991751) {
            mask |= 1u << i;
        }
    }
    return mask;
}

EngineFragmentOutput ps87_covered_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    SurfaceLitAttributes a = evaluate_material(s);
    precise float mode = frame.environment.w;
    precise float3 color = ((float3)(0.0));
    if (mode>=1.0&&mode<=6.0) {color=engine_debug(s,a,mode);}
    else {color=qcm_ps87_projection_shade(s,a,params.prefix_words);}
    uint coverage = 0xffffffffu;
    if (params.engine_alpha_cutoff>=0.0) {coverage=evaluate_coverage(s);}
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),coverage);
}