/** @brief 保留非区域分支三个原始蒙皮方向，独立材质球使用预览几何的切线基。 */
VertexOutput character_nonregional_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 重放四个原始选择均关闭时，零采样值解包出的切线空间方向。 */
MaterialAttributes evaluate_material(Surface surface) {
    float3 tangent = surface.world_tangent.xyz;
    float3 bitangent = cross(surface.raw_world_normal, tangent) * surface.world_tangent.w;
    if (params.native_frame != 0u) {
        tangent = surface.normal_transforms[0].xyz;
        bitangent = surface.normal_transforms[1].xyz;
    }
    const float3 normal = -tangent - bitangent;
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.f0 = 0.04;
    result.normal = normalize(normal - (2.0 * min(0.0, dot(normal, surface.view_dir))) * surface.view_dir);
    result.roughness = 1.0;
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
