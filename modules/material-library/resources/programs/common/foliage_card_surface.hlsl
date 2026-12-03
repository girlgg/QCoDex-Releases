VertexOutput card_vertex(VertexInput input) {
    VertexOutput output = foliage_prepare_color_vertex(input, engine_vertex_values(input));
    output = placed_prepare_tangent_basis(input, output);
    return output;
}

MaterialAttributes evaluate_material(Surface surface) {
    const float4 card = foliage_color_coverage(surface);
    const float4 packed = sample_leaf_normal_smoothness(surface.uv);
    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy))) * (surface.front_facing ? 1.0 : -1.0);
    float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    // 颜色程序用这条面向观察方向的主法线构造第一组光照输入。
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = card.rgb;
    result.normal = normalize(normal);
    result.roughness = 1.0 - saturate(packed.a);
    result.occlusion = 1.0;
    result.opacity = card.a;
    return result;
}
