// Layer colour output: current layer_controls selects basic, remap or
// nonlinear tint. Coefficients and optional mask come from original inputs.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float2 uv = s.uv * params.uv_scale + params.uv_offset;
    if (params.uv_mode != 0u) {
        // The same file-owned local/pass/atlas helper serves other layer
        // outputs. Original native bindings supply every consumed operand.
        uv = qcm_map_layer_authored_uv(s.uv,
            float4(params.uv_scale, params.uv_offset), params.layer_controls,
            params.uv_tile, params.uv_motion, params.uv_affine, params.uv_atlas_phase);
    }
    precise float4 color = sample_color(uv) * params.color_factor;
    if (params.multiply_vertex_color != 0u) {
        color *= s.color;
    }
    uint controls = params.layer_controls.x;
    bool color_enabled = (controls & 128u) != 0u;
    uint mode = select(color_enabled, select((controls & 536870912u) != 0u, 1u, select((controls & 2147483648u) != 0u, 2u, 0u)), 0u);
    precise float3 tinted = qcm_layer_tint(color.rgb, params.tint, params.reference, params.scale, mode);
    precise float mask = mat_channel(sample_tint_mask(uv), params.tint_mask_channel);
    a.albedo = lerp(color.rgb, tinted, mask);
    if (mode == 2u && mask != 1.0) {
        precise float3 q = ((float3)(0.5)) + mask * (sqrt(params.tint) - ((float3)(0.5)));
        precise float3 x = sqrt(color.rgb);
        precise float3 y = ((((float3)(1.0)) - 2.0 * q) * x + 2.0 * q) * x;
        a.albedo = y * y;
    }
    a.opacity = color.a;
    precise float3 local = qcm_normal_ga(sample_normal(uv), params.normal_strength);
    a.normal = mat_apply_normal(s, local, 1.0);
    a.emissive = sample_emissive(uv).rgb * params.emissive_color;
    return a;
}