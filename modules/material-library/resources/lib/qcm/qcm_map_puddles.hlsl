// requires: qcm_map_layers, qcm_map_weather_depth

/** @brief 原相机距离衰减，使用 MP 0810284a / 081028a5 和 SP 0808209e / 080820f9 的默认值。 */
float qcm_map_weather_falloff(float3 source_position) {
    const float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    const float distance_to_eye = length(source_position - source_eye);
    return 1.0 - saturate((distance_to_eye - 1600.0) / 2400.0);
}

/** @brief FF25 普通接收面的积水水膜混合量。
 * @note PSB2DFC2 %6297–%6359 与 PS010AC7 %6378–%6440 的普通接收面分支。
 */
float qcm_map_puddle_film(Surface surface, float3 source_position, bool prefers_smooth,
    float smoothness, float wet_response, float puddles) {
    if (prefers_smooth || puddles <= 0.0) {
        return 0.0;
    }
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    // MP 087aa9c3 / 087aaa31：.97 到 1 的坡度区间，-0.15 到 0 的强度区间。
    const float slope = saturate((dot(normalize(surface.world_normal), source_up) - 0.97) / (1.0 - 0.97));
    const float response = saturate(wet_response);
    const float amount = saturate(puddles + (puddles - response * response) * 0.25);
    if (amount == 0.0 || slope == 0.0) {
        return 0.0;
    }
    const float squared_smoothness = smoothness * smoothness;
    const float film = saturate((amount - squared_smoothness * squared_smoothness + 0.15) / 0.15);
    return film * slope * qcm_map_weather_falloff(source_position);
}

/** @brief PSB2DFC2 %6667–%6736 与 PS010AC7 %6744–%6813 的水膜 F0，保留原平方根和倒数近似。 */
float3 qcm_map_puddle_f0(float3 f0) {
    const float3 root = asfloat((asint(f0) >> 1) + 532487669);
    const float3 ior = 2.0 * asfloat(2129859010 - asint(1.0 - root));
    const float3 ratio = (asfloat(0x40154fdfu) - ior) *
        asfloat(2129859010 - asint(asfloat(0x3eaa7ef8u) + ior));
    return max(0.025, ratio * ratio);
}

/** @brief 全局及区域积水与降雨共享原深度滤波入口。 */
float qcm_map_weather_visibility(Surface surface, float3 source_position, bool slope_blend) {
    if (engine_map_classified_counts().w == 0u) {
        return 1.0;
    }
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    const float face_normal_z = dot(surface.raw_world_normal, source_up) * (surface.front_facing ? 1.0 : -1.0);
    const float random = engine_map_classified_weather_noise(uint2(surface.fragment_position.xy));
    return qcm_weather_pixel_exposed(source_position, face_normal_z, random, slope_blend);
}

/** @brief 两个原生普通表面程序共同使用的水膜漫反射、F0、法线和光滑度响应。 */
void qcm_apply_puddle_weather(Surface surface, float3 source_position, bool prefers_smooth,
    float2 authored_response, float base_wetness, float puddles, inout SurfaceLitAttributes material) {
    const float response = qcm_map_wet_response(
        material.reflectance, material.smoothness, authored_response, prefers_smooth);
    const float film =
        qcm_map_puddle_film(surface, source_position, prefers_smooth, material.smoothness, response, puddles);
    const float wetness = max(base_wetness, saturate(film * asfloat(0x42a9ffffu) + asfloat(0xbeaaaaaau)));
    if (wetness > 0.0 || film > 0.0) {
        const float3 diffuse = qcm_map_wet_diffuse(surface_lit_diffuse(material), response, wetness);
        material.diffuse_override = float4(diffuse, 1.0);
    }
    if (film > 0.0) {
        const float3 f0 = surface_lit_f0(material);
        material.f0_override = float4(lerp(f0, qcm_map_puddle_f0(f0), film), 1.0);
        material.normal = normalize(lerp(material.normal, normalize(surface.world_normal), film));
        material.smoothness = lerp(material.smoothness, 1.0, film);
    }
}
