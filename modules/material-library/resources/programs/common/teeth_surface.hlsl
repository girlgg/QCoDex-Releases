/** @brief 按原生 VS 对参考姿态的三个 Half4 方向逐列变换和归一化。 */
VertexOutput teeth_surface_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 读取原始 t32.B 染色、t33.RG 法线和 B 遮蔽以及 t34.RGB/A 颜色和光滑度。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float4 color_gloss = sample_color_gloss(surface.uv);
    const float3 normal_data = sample_normal(surface.uv).rgb;
    const float tint_mask = sample_surface_mask(surface.uv).b;
    float3 color = lerp(color_gloss.rgb * params.color_tint, color_gloss.rgb, tint_mask);
    if (params.replace_tint != 0u) {
        color = lerp(color, params.replacement, tint_mask);
    }

    const float2 xy = normal_data.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    float3 tangent = surface.world_tangent.xyz;
    float3 normal = surface.raw_world_normal;
    float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;
    if (params.native_frame != 0u) {
        tangent = surface.normal_transforms[0].xyz;
        bitangent = surface.normal_transforms[1].xyz;
        normal = surface.normal_transforms[2].xyz;
    }

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(color * params.color_scale);
    result.f0 = 0.04;
    result.normal = normalize(tangent * xy.x + bitangent * xy.y + normal * z);
    result.roughness = 1.0 - saturate(color_gloss.a);
    result.occlusion = saturate(normal_data.b);
    result.opacity = 1.0;
    return result;
}
