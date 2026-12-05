/** @brief 读同一个原始 ColorMap 页的合法核心区域，页边沿参与线性过滤。 */
bool lookup_source_color_map(float2 source_xz, out float3 color) {
    uint width, height;
    source_color_map_pages_texture.GetDimensions(width, height);
    color = 0.0;
    for (uint page = 0; page < height; ++page) {
        const float4 bounds = load_source_color_map_pages(int2(0, page), 0);
        if (all(source_xz >= bounds.xy) && all(source_xz < bounds.zw)) {
            const float4 transform = load_source_color_map_pages(int2(1, page), 0);
            const float2 uv = source_xz * transform.xy + transform.zw;
            color = sample_source_color_map_level(uv, page, 0.0).rgb;
            return true;
        }
    }
    return false;
}

/** @brief 原始零宽度淡化低于阈值取一，达到或超过阈值取零。 */
float receiver_height_fade(float distance, float width) {
    if (width == 0.0) {
        return distance < 0.0 ? 1.0 : 0.0;
    }
    return saturate(1.0 - distance / width);
}

/** @brief 按原始遮罩或高差与坡度参数混合局部表面和有完整来源覆盖的地形页。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float3 source = engine_source_position(surface.world_position);
    const float3 geometric = normalize(surface.raw_world_normal);
    const float2 terrain_dx = ddx_coarse(source.xz);
    const float2 terrain_dy = ddy_coarse(source.xz);
    const float3 dx_position = ddx_coarse(surface.world_position);
    const float3 dy_position = ddy_coarse(surface.world_position);
    terrain_detail_values local = terrain_detail_surface(surface, dx_position, dy_position);
    const float3 source_normal = mul(transpose(frame.model_direction), geometric);
    if (params.project_color_map != 0) {
        float3 color_map;
        if (!lookup_source_color_map(source.xz, color_map)) {
            return terrain_receiver_diagnostic(surface);
        }
        if (params.project_color_map == 1) {
            const float luminance = dot(local.color, float3(0.2126, 0.7152, 0.0722));
            const float2 components = float2(luminance, source_normal.y);
            const float2 remapped = saturate((components - params.color_map_ranges.xz) /
                (params.color_map_ranges.yw - params.color_map_ranges.xz));
            local.color = lerp(local.color, terrain_detail_overlay_local_color(local.color, color_map),
                saturate(dot(remapped, params.color_map_strength)));
        } else {
            local.color = lerp(local.color, 2.0 * local.color * color_map, params.color_map_strength.x);
        }
    }
    float2 terrain_uv;
    const int page = terrain_atlas_page(source.xz, terrain_uv);
    if (page < 0) {
        return terrain_receiver_diagnostic(surface);
    }

    float weight;
    if (params.use_terrain_mask != 0) {
        weight = saturate(sample_terrain_mix_mask(surface.uv_layers[2]).r);
    } else {
        const float4 height_transform = load_page_transforms(int2(1, page), 0);
        const float2 height_uv = source.xz * height_transform.xy + height_transform.zw;
        const float height = sample_ground_height_level(height_uv, page, 0.0).r * params.height_scale_bias.x +
            params.height_scale_bias.y;
        const float distance = source.y - height - 0.01;
        const float2 fade = float2(
            receiver_height_fade(distance, params.receiver_fade.x), receiver_height_fade(distance, params.receiver_fade.y));
        weight = lerp(fade.y, fade.x, abs(source_normal.y));
    }
    const float4 atlas = sample_atlas_surface_level(terrain_uv, page, 0.0);
    const float3 ground_normal = terrain_atlas_local_normal(surface, terrain_uv, page, atlas.g,
        terrain_dx, terrain_dy, dx_position, dy_position, params.use_local_terrain_normal != 0);
    local.normal = lerp(local.normal, ground_normal, weight);
    local.color = lerp(local.color, sample_atlas_color_level(terrain_uv, page, 0.0).rgb, weight);
    local.smoothness = lerp(local.smoothness, atlas.a, weight);
    local.occlusion = lerp(local.occlusion, atlas.b, weight);
    return terrain_detail_response(surface, local);
}
