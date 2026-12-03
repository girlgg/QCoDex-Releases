MaterialAttributes evaluate_material(Surface surface) {
    MaterialAttributes result;
    result.color = sample_color(surface.uv).rgb;
    result.normal = surface.world_normal;
    result.opacity = terrain_hole_coverage(surface.uv);
    result.occlusion = 1.0;
    result.roughness = 1.0;
    result.lighting_ready = false;

    const float2 tile_uv = surface.uv * params.raster_uv.xy + params.raster_uv.zw;
    float4 coverage;
    if (terrain_raster_sample(tile_uv, coverage)) {
        terrain_atlas_sample(tile_uv, result.color, result.normal, result.occlusion, result.roughness);
        result.lighting_ready = true;
    } else if (terrain_covered_sample(authored_normal_texture, tile_uv, coverage) && coverage.w > 0.0) {
        result.normal = normalize(coverage.ywz);
        result.lighting_ready = true;
    }
    return result;
}
