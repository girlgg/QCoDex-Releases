VertexOutput display_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv * params.uv_scale + params.uv_offset;
    const float3 grid = sample_grid_bias(uv * params.grid_uv_scale, 1.0).rgb;
    const float grid_weight = max(max(grid.r, grid.g), grid.b);
    const float3 geometric_normal = normalize(surface.raw_world_normal);
    float3 normal = geometric_normal;
    float3 display = sample_display(uv * params.display_atlas_scale).rgb;
    if (params.select_face_normal != 0u && surface.color.r > 0.5) {
        const float4 packed = sample_face_normal(surface.uv * params.face_normal_uv_scale);
        const float2 xy = packed.rg * 2.0 - 1.0;
        const float z = sqrt(saturate(1.0 - dot(xy, xy)));
        normal = normalize(xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
            z * surface.raw_world_normal);
        display *= packed.a;
    }
    const float edge = 1.0 - saturate(dot(surface.view_dir, geometric_normal));

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(lerp(0.1, grid * 0.08, grid_weight));
    result.roughness = 1.0 - saturate(0.5 + 0.4 * grid_weight);
    result.normal = normal;
    result.emission = grid * (pow(display, 1.0 + 2.0 * edge) + params.edge_emission * edge) *
        (params.emission_strength * params.preview_radiance_scale);
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
