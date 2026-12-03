/** @brief 按原生面部程序变换显式 T、B、N。独立材质球保留工作台切线架。 */
VertexOutput face_skin_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 重放 7adfbc07 的原生主层，并在参考状态核对贴图颜色、遮蔽和法线。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float4 color_gloss = sample_color_gloss(surface.uv);
    const float3 normal_data = sample_normal(surface.uv).rgb;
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

    normal = normalize((tangent * xy.x + bitangent * xy.y) * params.surface_scale.x + normal * z);
    // 原始负视线点积路径将法线投影到观察方向的垂面。
    normal = normalize(normal - min(0.0, dot(normal, surface.view_dir)) * surface.view_dir);
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = color_gloss.rgb;
    result.f0 = 0.04;
    result.normal = normal;
    result.roughness = 1.0 - saturate(color_gloss.a * params.surface_scale.y);
    result.occlusion = saturate(normal_data.b);
    result.opacity = 1.0;
    return result;
}
