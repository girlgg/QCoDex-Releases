/** @brief 从原始放置的 X 列得到细节 UV 比例，保留局部顶点本身的基础 UV。 */
VertexOutput tiled_detail_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv1 = output.uv * length(input.instance0.xyz) * params.tile_scale;
    return output;
}

/** @brief 根据金属度采样原始细节层，并还原局部颜色、镜面和法线输入。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float4 base_fields = sample_base_normal(surface.uv);
    const float4 base = sample_base_color(surface.uv);
    // 原始 round_ne 在 0.5 处选择零层。
    const uint layer = base_fields.b > 0.5 ? 1u : 0u;
    const float4 detail = sample_detail(surface.uv_layers[1], layer);
    const float metalness = saturate(base_fields.b);
    const float tint_weight = (1.0 - metalness) * base_fields.a;
    const float3 base_color = saturate(lerp(base.rgb, 2.0 * base.rgb * params.tint, tint_weight));
    const float lower = clamp(params.gloss_and_normal.x, 0.0001, 1.0);
    const float upper = max(lower, saturate(params.gloss_and_normal.y));
    const float gloss = saturate(lower + (upper - lower) * base.a + (detail.b - 0.5) * params.gloss_and_normal.w);
    const float2 base_xy = base_fields.rg * 2.0 - 1.0;
    const float2 xy = base_xy + (detail.rg * 2.0 - 1.0) * params.gloss_and_normal.z;
    const float z = sqrt(saturate(1.0 - dot(base_xy, base_xy)));
    float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = base_color * (1.0 - metalness);
    result.f0 = lerp(float3(0.04, 0.04, 0.04), base_color, metalness);
    result.normal = normalize(normal);
    result.roughness = 1.0 - gloss;
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
