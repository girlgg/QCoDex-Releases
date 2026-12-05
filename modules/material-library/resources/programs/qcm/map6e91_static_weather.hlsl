SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_Map6e91LayerSample layer_samples[4];
    SurfaceLitAttributes material = qcm_map6e91_evaluate(s, layer_samples);
    float puddles = 0.0;
    const float3 source_position = engine_source_position(s.world_position);
    if (material.material_valid && params.source_puddle_fallback != 0u && (params.prefix.z & 64u) != 0u) {
        const uint count = engine_map_spatial_puddle_count();
        puddles = frame.map_time.y;
        if (count != 0u) {
            puddles = qcm_weather_spatial_puddles(s, source_position, count, puddles);
        }
    }
    if (puddles > 0.0) {
        const uint surface_type = (params.prefix.w >> 12u) & 15u;
        const float3 weather = engine_map_surface_weather();
        const float visibility = qcm_map_weather_visibility(s, source_position, false);
        qcm_apply_puddle_weather(s, source_position, surface_type >= 1u && surface_type <= 10u,
            weather.xy, weather.z, puddles * visibility, material);
        if (weather.z > 0.0) {
            material.normal = qcm_map6e91_surface_rain(s, material.normal, surface_type);
            material.normal = qcm_map6e91_global_wind_normal(s, material.normal, surface_type);
        }
    } else {
        qcm_map6e91_apply_weather(s, material);
    }
    qcm_apply_classified_weather(s, params.prefix, params.l0_words.x,
        params.source_classified_weather_depth_filter, material);
    surface_lit_native_local_inputs(material, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return material;
}
