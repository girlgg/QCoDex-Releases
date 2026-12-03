/** @brief 原始接收面通过局部高度和完整虚拟页足迹读取地形表面。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float3 source = engine_source_position(surface.world_position);
    const float2 terrain_uv = source.xz * params.atlas_uv.xy + params.atlas_uv.zw;
    float4 coverage;
    if (!terrain_raster_sample(terrain_uv, coverage)) {
        return terrain_receiver_diagnostic(surface);
    }

    const float2 height_uv = source.xz * params.height_uv.xy + params.height_uv.zw;
    const float height = sample_ground_height(height_uv).r * params.height_scale_bias.x + params.height_scale_bias.y;
    const float3 mesh_normal = normalize(surface.raw_world_normal);
    const float4 atlas = sample_atlas_surface(terrain_uv);
    const float4 local = sample_atlas_local_normal(terrain_uv);
    const float2 xz = sample_atlas_normal_xz(terrain_uv).rg;
    float3 ground_normal = mul(frame.model_direction, float3(xz.x, atlas.g, xz.y) * 2.0 - 1.0);
    if (any(local != 0.0)) {
        const float2 tangent = local.rg * 2.0 - 1.0;
        const float up = sqrt(saturate(1.0 - dot(tangent, tangent)));
        ground_normal = uv_derivative_normal(surface.world_position, mesh_normal, source.xz, float3(tangent, up), false);
    }

    return terrain_receiver_response(surface, source, height, params.receiver_fade,
        atlas, sample_atlas_color(terrain_uv).rgb, ground_normal);
}
