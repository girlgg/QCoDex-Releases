UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result;
    result.color = sample_color(surface.uv).rgb;
    float4 raster_sample;
    if (params.raster_uv.x > 0.0 && terrain_raster_sample(surface.uv * params.raster_uv.xy + params.raster_uv.zw, raster_sample)) {
        result.color = params.raster_color.xxx;
    }
    result.opacity = terrain_hole_coverage(surface.uv);
    return result;
}
