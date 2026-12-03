float3 qcm_map6e91_surface_weather(float3 colour, float reflectance, float smoothness,
    float2 authored, uint surface_type, float base_wetness) {
    float response = authored.y;
    if (response < 0.0) {
        const float fallback = surface_type >= 1u && surface_type <= 10u ? 1.0 : 0.0;
        const float surface_preference = authored.x >= 0.0 ? authored.x : fallback;
        const float surface_smoothness = lerp(saturate(smoothness), 1.0, surface_preference);
        const float range = saturate((reflectance - 0.1) * 10.0);
        const float reflectance_fade = range * range * (3.0 - 2.0 * range);
        response = saturate((asfloat(0x3f19999au) - surface_smoothness) * asfloat(0x40555555u)) * (1.0 - reflectance_fade);
    }
    const float3 wet = saturate(colour * (asfloat(0x3f515c31u) * colour + asfloat(0x3e40efddu)) + asfloat(0x3c887301u));
    return lerp(colour, wet, base_wetness * response);
}

/** @brief Source68 雨滴法线的局部预览，使用所选原天气行、源空间坡度和原距离衰减。
 * @note 该分支以原基底湿度计算局部偏移。游戏的积水混合和动态天气遮挡有独立输入。
 */
float3 qcm_map6e91_surface_rain(Surface surface, float3 normal, uint surface_type) {
    const float strength = engine_map_surface_rain_strength();
    const float wetness = frame.map_weather.x;
    const float excess = saturate(wetness - asfloat(0x3e99999au));
    if (strength <= 0.0 || excess <= 0.0 || (surface_type >= 1u && surface_type <= 10u)) {
        return normal;
    }
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    const float slope = saturate(dot(normalize(surface.world_normal), source_up));
    const float3 source_position = engine_source_position(surface.world_position);
    const float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    const float distance_to_eye = length(source_position - source_eye);
    const float falloff = 1.0 - saturate((distance_to_eye - 1600.0) / 2400.0);
    if (slope <= 0.65 || falloff <= 0.0) {
        return normal;
    }
    const float density = saturate(falloff * strength * (excess / (1.0 - excess))) * 4.0;
    const float2 uv = abs(source_position.xy) * 0.015;
    const float time = frame.map_weather.z;
    float2 offset = rain_drop_sample(engine_map_surface_rain_sample(uv + float2(0.25, 0.0)),
        (time + 0.13) * 1.4 - 1.0, saturate(density));
    offset += rain_drop_sample(engine_map_surface_rain_sample(uv + float2(-0.55, 0.31)),
        time * asfloat(0x3f94bc6au) - 0.678, saturate(density - 1.0));
    offset += rain_drop_sample(engine_map_surface_rain_sample(uv + float2(0.6, 0.85)),
        time * 1.358 - 0.342, saturate(density - 2.0));
    offset += rain_drop_sample(engine_map_surface_rain_sample(uv + float2(0.5, -0.75)),
        time * 1.582 + asfloat(0xbbc49c00u), saturate(density - 3.0));
    const float magnitude = wetness * saturate(slope * asfloat(0x4036db6du) + asfloat(0xbfedb6dau));
    const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
    const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
    return normalize(normal + magnitude * (source_x * offset.x + source_y * offset.y));
}

/** @brief FF25 原风纹的两档速度采样，使用已准备全局速度页的第 0 层。 */
float2 qcm_map6e91_wind_ripple_corner(float2 encoded_velocity, float2 source_xy, float time_seconds) {
    const float phase = encoded_velocity.x * 6.2831854820251465;
    const float2 direction = float2(cos(phase), sin(phase));
    const float2 transverse = float2(direction.y, -direction.x);
    const float raster_u = dot(source_xy, transverse) * 0.015625;
    const float along = dot(source_xy, direction);
    const float speed_log = log2(max(encoded_velocity.y * 32.0, 0.001));
    const float lower = exp2(floor(speed_log)) * 0.03125;
    const float2 bands = saturate(float2(lower, lower * 2.0));
    const float2 speeds = lerp(0.125, 1.0, bands);
    float2 values[2];
    [unroll]
    for (uint i = 0; i < 2; ++i) {
        // 原 PS 以浮点位型进行两个 0.75 幂近似。
        const float band_speed = saturate(asfloat(int((float(asint(speeds[i])) - 1065292416.0)
            * 0.75 + 1065292416.0)));
        const float band_amplitude = saturate(asfloat(int((float(asint(bands[i])) - 1065292416.0)
            * 0.75 + 1065292416.0))) * 2.0;
        const float raster_v = (along - band_speed * 32.0 * time_seconds) * 0.015625;
        const float2 sample_value = engine_map_wind_ripple_sample(float2(raster_u, raster_v));
        values[i] = float2(sample_value.x * transverse.x + sample_value.y * direction.x,
            sample_value.x * transverse.y + sample_value.y * direction.y) * band_amplitude;
    }
    return lerp(values[0], values[1], frac(speed_log));
}

float3 qcm_map6e91_global_wind_normal(Surface surface, float3 normal, uint surface_type) {
    if (!engine_map_wind_present() || (surface_type >= 1u && surface_type <= 10u)) {
        return normal;
    }
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    if (dot(normalize(surface.world_normal), source_up) < 0.9975640774) {
        return normal;
    }
    const float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    const float3 source_point = engine_source_position(surface.world_position);
    const float3 distance_components = abs(source_eye - source_point);
    const float edge_distance = max(distance_components.x, max(distance_components.y, distance_components.z));
    const float fade = saturate(1.0 - edge_distance / 128.0);
    const float weight = fade * fade * (3.0 - 2.0 * fade) * frame.map_weather.x;
    if (weight < 0.05) {
        return normal;
    }

    const float2 cell = source_point.xy / 16.0;
    const float2 coordinate = frac(cell);
    const int2 origin = int2(floor(source_eye.xy / 16.0)) - 4;
    const int2 base = int2(floor(cell)) - origin - 1;
    const float time_seconds = frame.map_weather.z;
    const float2 upper_left = qcm_map6e91_wind_ripple_corner(engine_map_wind_load(base), source_point.xy, time_seconds);
    const float2 upper_right =
        qcm_map6e91_wind_ripple_corner(engine_map_wind_load(base + int2(1, 0)), source_point.xy, time_seconds);
    const float2 lower_left =
        qcm_map6e91_wind_ripple_corner(engine_map_wind_load(base + int2(0, 1)), source_point.xy, time_seconds);
    const float2 lower_right =
        qcm_map6e91_wind_ripple_corner(engine_map_wind_load(base + int2(1, 1)), source_point.xy, time_seconds);
    const float2 slope = lerp(lerp(upper_left, upper_right, coordinate.x),
        lerp(lower_left, lower_right, coordinate.x), coordinate.y);
    const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
    const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
    return normalize(normal + weight * (source_x * slope.x + source_y * slope.y + source_up));
}

/** @brief 保留普通地图参考中的湿度、降雨和风对原表面的作用。 */
void qcm_map6e91_apply_weather(Surface s, inout SurfaceLitAttributes material) {
    const float3 weather = engine_map_surface_weather();
    if (material.material_valid && weather.z > 0.0 && (params.prefix.z & 64u) != 0u) {
        // PS6e91 %5082 使用已与 F0 分离的漫反射。只把静态湿度作用到这一分量。
        const float3 diffuse = surface_lit_diffuse(material);
        const uint surface_type = (params.prefix.w >> 12u) & 15u;
        const float3 wet_diffuse = qcm_map6e91_surface_weather(diffuse, material.reflectance, material.smoothness,
            weather.xy, surface_type, weather.z);
        material.diffuse_override = float4(wet_diffuse, 1.0);
        material.normal = qcm_map6e91_surface_rain(s, material.normal, surface_type);
        material.normal = qcm_map6e91_global_wind_normal(s, material.normal, surface_type);
    }
}
