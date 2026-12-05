struct terrain_receiver_weather_layer {
    float3 color;
    float3 normal;
    float smoothness;
};

/** @brief 只有带本地切线法线的接收面需要保留三个独立变换的原始方向。 */
VertexOutput terrain_receiver_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.local_surface_enabled != 0u) {
        output = placed_prepare_tangent_basis(input, output);
    }
    return output;
}

/** @brief 保留 2164243d 的 t32.R 噪声、t33.R UV 遮罩及 t34.R/G/BA 覆层响应。 */
terrain_receiver_weather_layer terrain_receiver_weather(Surface surface, float3 source, float3 source_normal) {
    terrain_receiver_weather_layer weather = {(float3)0, float3(0.0, 1.0, 0.0), 0.5};
    if (params.weather_enabled == 0u) {
        return weather;
    }
    const float weather_y = params.weather_instance_relative_height != 0u ? source.y - surface.source_instance_y : source.y;
    const float height = weathering_curve(weather_y, float2(0.0, params.weather_height.x));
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
    float3 local_color;
    float3 local_normal;
    float local_smoothness;
    float local_occlusion = 1.0;
    if (params.local_surface_enabled != 0u) {
        // 原始 t35.RG 重建切线法线，B 为遮蔽。t36.A 参与高度混合的光滑度。
        const float4 packed = sample_local_normal_occlusion(surface.uv);
        const float4 color_smoothness = sample_local_color_smoothness(surface.uv);
        const float2 xy = packed.rg * 2.0 - 1.0;
        const float z = sqrt(saturate(1.0 - dot(xy, xy)));
        local_color = color_smoothness.rgb;
        local_normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
            z * surface.raw_world_normal;
        local_smoothness = color_smoothness.a;
        local_occlusion = packed.b;
    } else {
        const terrain_receiver_weather_layer weather = terrain_receiver_weather(surface, source, source_normal);
        local_color = weather.color;
        local_normal = mul(frame.model_direction, weather.normal);
        local_smoothness = weather.smoothness;
    }
    const float3 direction = lerp(local_normal, ground_normal, weight);
    const float facing = dot(direction, surface.view_dir);
    response.normal = normalize(direction - surface.view_dir * (2.0 * min(facing, 0.0)));
    response.diffuse = saturate(lerp(local_color, base_color, weight));
    float smoothness = lerp(local_smoothness, atlas.a, weight);
    if (params.weather_enabled != 0u) {
        const float amount = params.weather_smoothness.y;
        const float response_weight = saturate(lerp(0.5 - 0.43 * amount, 0.5 + 0.5 * amount, smoothness));
        smoothness = lerp(smoothness, params.weather_smoothness.x, response_weight);
    }
    response.roughness = 1.0 - saturate(smoothness);
    const float raw_ao = saturate(lerp(local_occlusion, atlas.b, weight));
    const float power = exp2(-1.0 - 16.0 * response.roughness * response.roughness);
    response.occlusion = saturate(raw_ao - 1.0 + pow(saturate(dot(response.normal, surface.view_dir)) + raw_ao, power));
    response.opacity = 1.0;
    return response;
}
