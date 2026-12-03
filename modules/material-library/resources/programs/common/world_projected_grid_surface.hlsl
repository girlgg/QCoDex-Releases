VertexOutput projected_grid_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

/** @brief 按原始法线选择投影平面，并以原始场景单位采样网格。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float3 position = engine_source_position(surface.world_position);
    const float3 normal = normalize(surface.raw_world_normal);
    const float2 source_alignment = abs(float2(dot(normal, normalize(engine_column4(frame.model, 0).xyz)),
        dot(normal, normalize(engine_column4(frame.model, 1).xyz))));
    float2 projected = position.xy;
    if (source_alignment.y > 0.5) {
        projected = position.xz;
    } else if (source_alignment.x > 0.5) {
        projected = position.zy;
    }
    const float3 grid = sample_grid(projected * 0.78125).rgb;
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(pow(grid, 0.4545) * params.tint);
    result.normal = normal;
    // 原始 saturate(pow(1 + saturate(NdotV), 1 / 32)) 恒为 1。
    result.roughness = 0.0;
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
