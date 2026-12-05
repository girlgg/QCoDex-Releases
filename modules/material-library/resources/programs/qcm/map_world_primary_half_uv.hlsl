SurfaceLitAttributes evaluate_material(Surface s) {
    // PSB2DFC2 %438–%599: in the static branch the original UV first uses
    // centered stretch, then the authored scale, rotation and translation.
    float2 centered = (s.uv_layers[0] - 0.5) * qcm_map_half2(params.uv_optics.w) + 0.5;
    float2 scaled = centered * qcm_map_half2(params.layer_controls.z);
    float sine, cosine;
    sincos(f16tof32(params.uv_rotation.x >> 16u), sine, cosine);
    float2 uv = float2(cosine * scaled.x - sine * scaled.y, sine * scaled.x + cosine * scaled.y) +
        qcm_map_half2(params.layer_controls.w);

    uint flags = params.layer_controls.x;
    float4 color = 1.0;
    float4 normal = float4(0.0, 0.5, 1.0, 0.5);
    float4 tint = 1.0;
    if (qcm_map_layer_bit(flags, 7u)) {
        color = sample_l0_color(uv);
    }
    if (qcm_map_layer_bit(flags, 8u)) {
        normal = sample_l0_normal(uv);
    }
    if (qcm_map_layer_bit(flags, 12u)) {
        tint = sample_l0_tint_mask(uv);
    }
    qcm_map_layer local = qcm_map_layer_local(
        params.layer_controls, params.channel_coefficients, uint4(0u, 0u, 0u, 0u), params.tint_coefficients,
        params.uv_optics, color, normal, tint, float4(0.0, 0.0, 0.0, 0.0));
    SurfaceLitAttributes result = qcm_map_layer_surface_output(
        s, local, params.prefix_words, 0u, float3(0.0, 0.0, 0.0), surface_lit_side_defaults());
    engine_map_decal_surface(s, result.albedo, result.normal, result.reflectance, result.smoothness, result.occlusion);
    const float3 weather = engine_map_surface_weather();
    if ((params.prefix_words.z & 64u) != 0u) {
        const float3 source_position = engine_source_position(s.world_position);
        const float3 regional = qcm_regional_rain_at(s, source_position, weather.z);
        const uint surface_type = (params.prefix_words.w >> 14u) & 15u;
        qcm_apply_puddle_weather(s, source_position, surface_type >= 1u && surface_type <= 10u,
            weather.xy, regional.x, regional.z, result);
        result.normal = qcm_regional_rain_normal(s, result.normal, surface_type, source_position, regional.x, regional.y);
    }
    return result;
}
