/** @brief 没有完整原始图集足迹的接收像素保留诊断色。 */
MaterialAttributes terrain_receiver_diagnostic(Surface surface) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.model = 1u;
    response.emission = float3(1.0, 0.0, 1.0);
    response.normal = surface.world_normal;
    response.roughness = 1.0;
    response.occlusion = 1.0;
    response.opacity = 1.0;
    return response;
}

struct terrain_receiver_weather_layer {
    float3 color;
    float3 normal;
    float smoothness;
};

/** @brief 保留 2164243d 的 t32.R 噪声、t33.R UV 遮罩及 t34.R/G/BA 覆层响应。 */
terrain_receiver_weather_layer terrain_receiver_weather(Surface surface, float3 source, float3 source_normal) {
    terrain_receiver_weather_layer weather = {(float3)0, float3(0.0, 1.0, 0.0), 0.5};
    if (params.weather_enabled == 0u) {
        return weather;
    }
    const float height = weathering_curve(source.y, float2(0.0, params.weather_height.x));
    const float noise = sample_weather_noise(source.xz * params.weather_uv_scales.y).r;
    const float noisy_mask = weathering_noise(noise, params.weather_polynomial);
    const float mask = lerp(noisy_mask, 1.0, weathering_curve(height, float2(params.weather_height.y, 1.0)));
    const float coverage = weathering_curve(height, params.weather_coverage_range) * mask;
    const float amount = saturate(coverage + params.weather_mask_bias) * sample_weather_mask(surface.uv).r;
    const float color_amount = amount * params.weather_tint.a;
    const float4 weather_surface_value = sample_weather_surface(source.xz * params.weather_uv_scales.x);
    weather.color = weathering_color(weather_surface_value.r, params.weather_tint.rgb) * color_amount;
    weather.smoothness = lerp(0.5, weather_surface_value.g, color_amount);

    const float3 direction = weathering_normal(source_normal, weather_surface_value.ba,
        0.5 * amount * params.weather_normal_strength);
    weather.normal = lerp(weather.normal, direction, weathering_ramp(color_amount, params.weather_normal_range));
    return weather;
}

/** @brief 用原始掩膜、图集法线和高度混合生成接收面的预览响应。 */
MaterialAttributes terrain_receiver_response(Surface surface, float3 source, float height, float2 receiver_fade,
    float4 atlas, float3 base_color, float3 ground_normal) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    const float distance = source.y - height - 0.01;
    const float2 fade = saturate(1.0 - distance / receiver_fade);
    const float3 mesh_normal = normalize(surface.raw_world_normal);
    const float3 source_normal = mul(transpose(frame.model_direction), mesh_normal);
    const float weight = saturate(lerp(fade.y, fade.x, abs(source_normal.y)));
    const terrain_receiver_weather_layer weather = terrain_receiver_weather(surface, source, source_normal);
    const float3 direction = lerp(mul(frame.model_direction, weather.normal), ground_normal, weight);
    const float facing = dot(direction, surface.view_dir);
    response.normal = normalize(direction - surface.view_dir * (2.0 * min(facing, 0.0)));
    response.diffuse = saturate(lerp(weather.color, base_color, weight));
    float smoothness = lerp(weather.smoothness, atlas.a, weight);
    if (params.weather_enabled != 0u) {
        const float amount = params.weather_smoothness.y;
        const float response_weight = saturate(lerp(0.5 - 0.43 * amount, 0.5 + 0.5 * amount, smoothness));
        smoothness = lerp(smoothness, params.weather_smoothness.x, response_weight);
    }
    response.roughness = 1.0 - saturate(smoothness);
    const float raw_ao = saturate(lerp(1.0, atlas.b, weight));
    const float power = exp2(-1.0 - 16.0 * response.roughness * response.roughness);
    response.occlusion = saturate(raw_ao - 1.0 + pow(saturate(dot(response.normal, surface.view_dir)) + raw_ao, power));
    response.opacity = 1.0;
    return response;
}
