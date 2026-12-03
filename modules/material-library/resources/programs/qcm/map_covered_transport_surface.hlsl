// Local six and prefix-selected direct/Ready. Screen diffusion and MFP light shape remain omitted.
SurfaceLitAttributes evaluate_material(Surface s) { return qcm_map_base_transport_surface(s, false); }
uint evaluate_coverage(Surface s) {
    float2 vertex_uv = qcm_map_layer_static_uv(s.uv_layers[0], params.l0_uv, params.l0_words);
    float2 uv = qcm_map_post_vertex_uv(vertex_uv, params.l0_words, params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    float2 dx = ddx_fine(uv) * params.coverage_derivative_scale;
    float2 dy = ddy_fine(uv) * params.coverage_derivative_scale;
    float2 sx = dx * params.coverage_width, sy = dy * params.coverage_width;
    // Preserve the finite preview floor rather than introducing native scene constants.
    float width = max(sqrt(max(dot(sx, sx), dot(sy, sy))), 0.000001);
    float scalar = qcm_map_replicated_coverage_scalar(s.color, params.l0_words, params.prefix_words, params.preview_coverage_fade);
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 4u); ++i) {
        float2 offset = engine_sample_offset(count, i);
        float red = sample_l0_coverage_mask(uv + offset.x * dx + offset.y * dy).r;
        if (qcm_map_smooth_coverage(red, width) * scalar > 0.5019608139991751) mask |= 1u << i;
    }
    return mask;
}
