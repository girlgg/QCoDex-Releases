/** @brief 在模型预览中保留原始区域表面顶点的三列蒙皮方向。 */
VertexOutput character_region_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 重放原始区域选择及静态参考状态的主表面输出。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float2 color_uv = surface.uv_layers[0];
    const float2 repeat_uv = surface.uv_layers[1];
    const uint3 region_bits = uint3(round(sample_regions(repeat_uv).rgb));
    const uint region = min(region_bits.r + 2u * region_bits.g + 4u * region_bits.b, 3u);
    const float4 region_scale = float4(1.5, 2.0, 2.5, 1.0);
    const float2 normal_uv = repeat_uv * (5.0 * params.surface_scale.x * region_scale[region]);
    const float2 xy = sample_normal_layers(normal_uv, params.region_slices[region]).rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));

    float3 tangent = surface.world_tangent.xyz;
    float3 normal = surface.raw_world_normal;
    float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;
    if (params.native_frame != 0u) {
        tangent = surface.normal_transforms[0].xyz;
        bitangent = surface.normal_transforms[1].xyz;
        normal = surface.normal_transforms[2].xyz;
    }
    normal = normalize(tangent * xy.x + bitangent * xy.y + normal * z);
    normal = normalize(normal - (2.0 * min(0.0, dot(normal, surface.view_dir))) * surface.view_dir);

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = sample_color(color_uv).rgb;
    result.f0 = 0.04;
    result.normal = normal;
    result.roughness = 1.0 - saturate(params.surface_scale.y);
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
