/** @brief 按已准备的原始骨架方向放置徽章，保留几何的 UV0 和顶点选择值。 */
VertexOutput character_patch_vertex(VertexInput input) {
    return placed_prepare_explicit_tangent_basis(input, engine_vertex_values(input));
}

/** @brief 对选中的原始贴图执行 84689a1a 的静态非区域颜色、光滑度与切线法线响应。 */
MaterialAttributes evaluate_material(Surface surface) {
    const uint patch = min(uint(floor(4.0 * surface.color.b)), 3u);
    const float2 uv = surface.uv;
    // 在可能出现不同原始选择值的图元内保留正确的 UV 导数。
    const float2 dx = ddx(uv);
    const float2 dy = ddy(uv);
    float4 color = 0.0;
    float2 normal_xy = 0.0;
    if ((params.enabled_patches & (1u << patch)) != 0u) {
        switch (patch) {
        case 0u:
            color = sample_morale_color_grad(uv, dx, dy);
            normal_xy = sample_morale_normal_grad(uv, dx, dy).rg;
            break;
        case 1u:
            color = sample_class_color_grad(uv, dx, dy);
            normal_xy = sample_class_normal_grad(uv, dx, dy).rg;
            break;
        case 2u:
            color = sample_faction_color_grad(uv, dx, dy);
            normal_xy = sample_faction_normal_grad(uv, dx, dy).rg;
            break;
        default:
            color = sample_platoon_color_grad(uv, dx, dy);
            normal_xy = sample_platoon_normal_grad(uv, dx, dy).rg;
            break;
        }
    }
    const float2 xy = normal_xy * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 normal = xy.x * surface.normal_transforms[0].xyz + xy.y * surface.normal_transforms[1].xyz +
        z * surface.normal_transforms[2].xyz;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = saturate(color.rgb);
    result.f0 = 0.04;
    result.normal = normalize(normal - (2.0 * min(0.0, dot(normal, surface.view_dir))) * surface.view_dir);
    result.roughness = 1.0 - saturate(color.a);
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
