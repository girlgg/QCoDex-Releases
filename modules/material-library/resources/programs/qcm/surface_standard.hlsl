// standard surface; same mask, GA normal, reflectance and smoothness
// contracts and authored vertex-colour preview option as the original.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    float4 color = sample_color(s.uv) * params.color_factor;
    if (params.multiply_vertex_color != 0u) color *= s.color;
    float mask = mat_channel(sample_tint_mask(s.uv), params.tint_mask_channel);
    a.albedo = mat_blend_multiply(color.rgb, params.tint, mask);
    a.opacity = color.a;
    float3 local = qcm_normal_ga(sample_normal(s.uv), params.normal_strength);
    a.normal = mat_apply_normal(s, local, 1.0);
    a.reflectance = mat_channel(sample_reflectance(s.uv), params.reflectance_channel) * params.reflectance_scale + params.reflectance_bias;
    a.smoothness = saturate(mat_channel(sample_smoothness(s.uv), params.smoothness_channel) * params.smoothness_scale + params.smoothness_bias);
    return a;
}
