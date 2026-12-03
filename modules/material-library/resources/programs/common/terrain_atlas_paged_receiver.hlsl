/** @brief 在来源页数组内选择完整采样足迹，优先使用原始图块内部。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float3 source = engine_source_position(surface.world_position);
    const float2 dx_uv = ddx_coarse(source.xz);
    const float2 dy_uv = ddy_coarse(source.xz);
    const float3 dx_position = ddx_coarse(surface.world_position);
    const float3 dy_position = ddy_coarse(surface.world_position);
    float2 terrain_uv;
    const int selected = terrain_atlas_page(source.xz, terrain_uv);
    if (selected < 0) {
        return terrain_receiver_diagnostic(surface);
    }

    const float4 height_transform = load_page_transforms(int2(1, selected), 0);
    const float2 height_uv = source.xz * height_transform.xy + height_transform.zw;
    const float ground = sample_ground_height_level(height_uv, selected, 0.0).r * params.height_scale_bias.x
        + params.height_scale_bias.y;
    const float4 atlas = sample_atlas_surface_level(terrain_uv, selected, 0.0);
    const float3 ground_normal = terrain_atlas_local_normal(surface, terrain_uv, selected, atlas.g,
        dx_uv, dy_uv, dx_position, dy_position);

    return terrain_receiver_response(surface, source, ground, params.receiver_fade,
        atlas, sample_atlas_color_level(terrain_uv, selected, 0.0).rgb, ground_normal);
}
