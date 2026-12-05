/** @brief 从完整文件页读取原生地表法线，扩展页局部法线用接收网格的原始粗导数重建。 */
float3 terrain_atlas_local_normal(Surface surface, float2 terrain_uv, int page, float atlas_normal_y,
    float2 dx_uv, float2 dy_uv, float3 dx_position, float3 dy_position, bool use_local_normal = true) {
    const float4 local = use_local_normal ? sample_atlas_local_normal_level(terrain_uv, page, 0.0) : 0.0;
    const float2 xz = sample_atlas_normal_xz_level(terrain_uv, page, 0.0).rg;
    if (any(local != 0.0)) {
        const float2 tangent = local.rg * 2.0 - 1.0;
        const float up = sqrt(saturate(1.0 - dot(tangent, tangent)));
        return uv_derivative_normal_from_gradients(normalize(surface.raw_world_normal), float3(tangent, up),
            dx_uv, dy_uv, dx_position, dy_position, false);
    }
    return mul(frame.model_direction, float3(xz.x, atlas_normal_y, xz.y) * 2.0 - 1.0);
}
