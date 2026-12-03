// requires: rain_sample
float iw24_weather_depth_comparison(float2 uv, float depth, uint2 extent) {
    const float2 location = uv * float2(extent) - 0.5;
    const int2 at = int2(floor(location));
    const int2 last = int2(extent) - 1;
    const float2 weight = frac(location);
    const float4 values = float4(
        engine_projected_weather_depth(clamp(at, 0, last)),
        engine_projected_weather_depth(clamp(at + int2(1, 0), 0, last)),
        engine_projected_weather_depth(clamp(at + int2(0, 1), 0, last)),
        engine_projected_weather_depth(clamp(at + int2(1, 1), 0, last)));
    const float4 lit = step(values, depth);
    return lerp(lerp(lit.x, lit.y, weight.x), lerp(lit.z, lit.w, weight.x), weight.y);
}

/** @brief 采样 FF24 World 静态反向深度，使用原四点 PCF 与当前视图稳定像素相位。 */
float iw24_weather_projected_exposure(float3 source_position, float2 pixel) {
    const float4 source_point = float4(source_position, 1.0);
    const float2 uv = float2(dot(engine_projected_weather_constants(0), source_point), dot(engine_projected_weather_constants(1), source_point));
    if (any(uv < 0.0) || any(uv > 1.0)) {
        return 0.0;
    }
    const uint2 extent = engine_projected_weather_extent();
    const float4 sampling = engine_projected_weather_constants(3);
    const float jitter = frac(52.9829189 * frac(dot(floor(pixel), float2(0.06711056, 0.00583715))));
    const float depth = dot(engine_projected_weather_constants(2), source_point) + sampling.x * jitter;
    const float angle = jitter * 6.2831854820251465;
    const float2 direction = float2(cos(angle), sin(angle)) * sampling.y;
    const float2 turn = float2(-direction.y, direction.x);
    const float diagonal = asfloat(0x3f350b0fu);
    return 0.25 * (
        iw24_weather_depth_comparison(uv + diagonal * (direction - turn), depth, extent) +
        iw24_weather_depth_comparison(uv + 0.75 * turn, depth, extent) +
        iw24_weather_depth_comparison(uv - 0.5 * diagonal * (direction + turn), depth, extent) +
        iw24_weather_depth_comparison(uv + 0.25 * direction, depth, extent));
}

/** @brief 在受体的原材质局部属性上应用遮挡后的湿度和四个雨法线相位。 */
void iw24_apply_projected_weather(Surface s, float2 pixel, float3 weather, float reflectance, float smoothness,
    inout float3 albedo, inout float3 normal) {
    const float4 sampling = engine_projected_weather_constants(3);
    if (sampling.z == 0.0 || weather.x <= 0.0) {
        return;
    }
    const float3 position = engine_source_position(s.world_position);
    const float mask = iw24_weather_projected_exposure(position, pixel);
    const float wetness = saturate(2.5 * mask * weather.x);
    const float range = saturate((reflectance - 0.1) * 10.0);
    const float response = saturate((0.6 - smoothness) * 3.3333332538604736) *
        (1.0 - range * range * (3.0 - 2.0 * range));
    const float3 wet_albedo = saturate(albedo * (asfloat(0x3f515c31u) * albedo + asfloat(0x3e40efddu)) +
        asfloat(0x3c887301u));
    albedo = lerp(albedo, wet_albedo, wetness * response);
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    const float slope = saturate(dot(normalize(s.world_normal), source_up));
    const float rain = saturate(mask * weather.y) * 4.0;
    if (rain <= 0.0 || slope <= 0.65 || sampling.w == 0.0) {
        return;
    }
    const float2 uv = abs(position.xy) * 0.015;
    const float seconds = weather.z;
    float2 drop = rain_drop_sample(engine_projected_weather_rain(
        uv + float2(0.25, 0.0)), (seconds + 0.13) * 1.4 - 1.0, saturate(rain));
    drop += rain_drop_sample(engine_projected_weather_rain(
        uv + float2(-0.55, 0.31)), seconds * asfloat(0x3f94bc6au) - 0.678, saturate(rain - 1.0));
    drop += rain_drop_sample(engine_projected_weather_rain(
        uv + float2(0.6, 0.85)), seconds * 1.358 - 0.342, saturate(rain - 2.0));
    drop += rain_drop_sample(engine_projected_weather_rain(
        uv + float2(0.5, -0.75)), seconds * 1.582 + asfloat(0xbbc49c00u), saturate(rain - 3.0));
    const float magnitude = wetness * saturate(slope * asfloat(0x4036db6du) + asfloat(0xbfedb6dau));
    const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
    const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
    normal = normalize(normal + magnitude * (source_x * drop.x + source_y * drop.y));
}
