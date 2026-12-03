MaterialAttributes evaluate_material(Surface surface) {
    const float3 source = engine_source_position(surface.world_position);
    const float2 dx_uv = ddx_coarse(source.xz);
    const float2 dy_uv = ddy_coarse(source.xz);
    const float3 dx_position = ddx_coarse(surface.world_position);
    const float3 dy_position = ddy_coarse(surface.world_position);
    const float coverage = saturate(sample_decal_coverage(surface.uv).r);
    float2 terrain_uv;
    const int selected = terrain_atlas_page(source.xz, terrain_uv);
    if (selected < 0) {
        MaterialAttributes diagnostic = terrain_receiver_diagnostic(surface);
        diagnostic.opacity = coverage;
        return diagnostic;
    }

    const float4 atlas = sample_atlas_surface_level(terrain_uv, selected, 0.0);
    const float3 normal = terrain_atlas_local_normal(surface, terrain_uv, selected, atlas.g,
        dx_uv, dy_uv, dx_position, dy_position);
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = normalize(normal - surface.view_dir * (2.0 * min(dot(normal, surface.view_dir), 0.0)));
    response.diffuse = saturate(sample_atlas_color_level(terrain_uv, selected, 0.0).rgb);
    response.roughness = 1.0 - saturate(atlas.a);
    response.occlusion = saturate(atlas.b);
    response.opacity = coverage;
    return response;
}
