VertexOutput bark_detail_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

MaterialAttributes evaluate_material(Surface surface) {
    const float2 base_uv = surface.uv * params.base_uv_scale;
    const float2 detail_uv = surface.uv * params.detail_uv_scale;
    const float4 color = sample_bark_color(base_uv);
    const float3 packed_normal = sample_bark_normal(base_uv).rgb;
    const float4 detail = sample_bark_detail(detail_uv, params.detail_layer);
    const float strength = params.detail_strength;
    const float value_scale = lerp(1.0, 2.0 * detail.a, strength);

    const float2 base_xy = 2.0 * packed_normal.rg - 1.0;
    const float base_z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    const float2 xy = base_xy + strength * (2.0 * detail.rg - 1.0);
    float3 normal = base_z * surface.raw_world_normal - xy.x * surface.world_tangent.xyz -
        xy.y * surface.normal_transforms[0].xyz;
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(2.0 * params.tint * color.rgb * value_scale);
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = result.receiver_dielectric_f0.xxx;
    result.receiver_source = float4(result.diffuse, 1.0);
    result.normal = normalize(normal);
    result.roughness = 1.0 - saturate(color.a * value_scale);
    result.occlusion = saturate(min(packed_normal.b, saturate(detail.b + 1.0 - saturate(strength))));
    result.opacity = 1.0;
    return result;
}
