VertexOutput decal_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = (surface.uv + params.uv_offset) * params.uv_scale;
    const float4 color = sample_coverage_mask(uv);
    const float4 packed = sample_decal_normal_smoothness(uv);
    const float2 xy = params.normal_enabled != 0u ? packed.rg * 2.0 - 1.0 : 0.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    float smoothness = params.smoothness;
    if (params.texture_smoothness == 1u) {
        smoothness *= packed.a;
    } else if (params.texture_smoothness == 2u) {
        smoothness *= packed.b;
    }
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(params.tint * (params.texture_color != 0u ? color.rgb : 1.0));
    result.normal = normalize(normal);
    result.roughness = 1.0 - saturate(smoothness);
    result.occlusion = 1.0;
    result.opacity = saturate(params.opacity * (params.coverage_from_texture != 0u ? color.a : 1.0));
    return result;
}
