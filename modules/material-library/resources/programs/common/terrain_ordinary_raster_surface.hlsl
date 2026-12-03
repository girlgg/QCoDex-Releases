MaterialAttributes evaluate_material(Surface surface) {
    MaterialAttributes result;
    result.color = sample_color(surface.uv).rgb;
    result.normal = surface.world_normal;
    result.opacity = terrain_hole_coverage(surface.uv);
    result.occlusion = 1.0;
    result.roughness = 1.0;
    result.lighting_ready = false;

    const float2 tile_uv = surface.uv * params.raster_uv.xy + params.raster_uv.zw;
    float4 raster_sample;
    if (terrain_raster_sample(tile_uv, raster_sample)) {
        if (params.composed_atlas > 0.0) {
            terrain_atlas_sample(tile_uv, result.color, result.normal, result.occlusion, result.roughness);
            result.lighting_ready = true;
            return result;
        }
        if (params.composed_surface > 0.0) {
            const float4 values = sample_surface_values(tile_uv);
            result.color = values.rgb;
            result.occlusion = values.a;
        } else if (params.retain_color_map == 0.0) {
            result.color = params.raster_color.xxx;
        }
        if (raster_sample.w > 0.0) {
            // 同一来源页的法线保留世界 X、Z、Y。四个采样都通过时才参与灯光。
            result.normal = normalize(raster_sample.ywz);
            result.lighting_ready = true;
        }
    } else if (params.composed_atlas > 0.0 &&
        terrain_covered_sample(authored_normal_texture, tile_uv, raster_sample) && raster_sample.w > 0.0) {
        result.normal = normalize(raster_sample.ywz);
        result.lighting_ready = true;
    }
    return result;
}
