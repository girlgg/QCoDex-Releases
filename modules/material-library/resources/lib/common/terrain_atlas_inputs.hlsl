/** @brief 解码已覆盖地形页的颜色、世界法线、AO 与光滑度。 */
void terrain_atlas_response(float3 color, float4 packed, float2 normal_xz, inout MaterialAttributes result) {
    result.color = color;
    result.normal = normalize(float3(normal_xz.x, packed.g, normal_xz.y) * 2.0 - 1.0);
    result.occlusion = packed.b;
    result.roughness = 1.0 - packed.a;
    result.lighting_ready = true;
    result.receiver_color_ready = true;
}

/** @brief 地表优先采完整的细页；再按相同覆盖约定采其原高度页的表面或法线。 */
void terrain_ground_atlas(float2 surface_uv, inout MaterialAttributes result) {
    const float2 tile_uv = surface_uv * params.raster_uv.xy + params.raster_uv.zw;
    float4 coverage;
    if (terrain_raster_sample(tile_uv, coverage)) {
        terrain_atlas_response(sample_atlas_color(tile_uv).rgb, sample_atlas_surface(tile_uv),
            sample_atlas_normal_xz(tile_uv).rg, result);
        return;
    }

    const bool has_coarse = params.coarse_uv.x > 0.0;
    const float2 coarse_uv = surface_uv * params.coarse_uv.xy + params.coarse_uv.zw;
    if (has_coarse && terrain_covered_sample(coarse_coverage_texture, coarse_uv, coverage)) {
        terrain_atlas_response(sample_coarse_atlas_color(coarse_uv).rgb, sample_coarse_atlas_surface(coarse_uv),
            sample_coarse_atlas_normal_xz(coarse_uv).rg, result);
        return;
    }

    if (terrain_covered_sample(authored_normal_texture, tile_uv, coverage) && coverage.w > 0.0) {
        result.normal = normalize(coverage.ywz);
        result.lighting_ready = true;
    } else if (has_coarse && terrain_covered_sample(coarse_authored_normal_texture, coarse_uv, coverage) &&
        coverage.w > 0.0) {
        result.normal = normalize(coverage.ywz);
        result.lighting_ready = true;
    }
}
