/** @brief 为原生角色着色路径传递三列参考蒙皮切线方向。 */
VertexOutput character_tinted_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 读取作者染色遮罩与原始主表面的颜色、方向、遮蔽和光滑度。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv_layers[0];
    const float4 color = sample_color(uv);
    const float4 normal_ao = sample_normal_ao(uv);
    const float mask = params.uniform_mask != 0u ? 1.0 : sample_tint_mask(uv).b;
    const float3 tint = lerp(params.tint, 1.0, mask * params.tint_release);
    const float2 xy = normal_ao.rg * 2.0 - 1.0;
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
    result.diffuse = saturate(color.rgb * tint);
    result.f0 = 0.04;
    result.normal = normal;
    result.roughness = 1.0 - saturate(color.a);
    result.occlusion = saturate(normal_ao.b);
    result.opacity = 1.0;
    return result;
}
