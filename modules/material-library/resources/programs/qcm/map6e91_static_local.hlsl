SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_Map6e91LayerSample layer_samples[4];
    SurfaceLitAttributes material = qcm_map6e91_evaluate(s, layer_samples);
    qcm_map6e91_apply_weather(s, material);
    qcm_apply_classified_weather(s, params.prefix, params.l0_words.x,
        params.source_classified_weather_depth_filter, material);
    surface_lit_native_local_inputs(material, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return material;
}
