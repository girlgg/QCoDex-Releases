// requires: qcm_map_puddles, qcm_map_weather_projection

/** @brief 直接求现版 FF25 MP 最近二维天气页的区域 R/G/B 分量。
 * @note cs_weather_hash_grid_compute 8f06b64c，%161–%245、%318、%404–%474。
 * @note R 为湿润，G 为降雨，B 为已核验的区域积水贡献。两个覆盖组按原序独立扣减。
 */
float3 qcm_regional_rain_texel(float2 source_xy, float global_wetness, float global_puddles, uint count) {
    float rain_budget = 1.0;
    float base_budget = 1.0;
    float rain = 0.0;
    float wetness = 0.0;
    float base_wetness = 0.0;
    float puddles = 0.0;
    const uint projected_count = engine_map_nearest_puddle_projection_count();
    const uint wetness_projected_count = engine_map_nearest_wetness_projection_count();
    const uint rain_projected_count = engine_map_nearest_rain_projection_count();
    [loop]
    for (uint index = 0; index < count; ++index) {
        const EngineRegionalRainVolume region = engine_map_regional_rain_volume(index);
        if (region.rain.w == 0.0) {
            break;
        }
        const float2 position = source_xy - region.center_edge_puddle.xy;
        const float2 local = float2(dot(position, region.axes.xy), dot(position, region.axes.zw));
        const float2 inside = region.extents_moisture.xy - abs(local);
        if (any(inside <= 0.0)) {
            continue;
        }
        const float inverse_edge = region.center_edge_puddle.z;
        const float blend = saturate(min(inside.x, inside.y) * inverse_edge + float(inverse_edge == 0.0));
        const float edge = blend * blend * (3.0 - 2.0 * blend);
        const uint flags = uint(region.rain.z);
        const float rain_weight = (flags & 3u) != 0u ? min(edge, rain_budget) : 0.0;
        const float base_weight = (flags & 4u) != 0u ? min(edge, base_budget) : 0.0;
        rain_budget -= rain_weight;
        base_budget -= base_weight;

        float rain_multiplier = 1.0;
        if (index < rain_projected_count && rain_weight > 0.0) {
            const EngineClassifiedWeatherVolume projected = engine_map_classified_volume(index);
            if (projected.precipitation_projection.y != 0.0) {
                const float2 uv = 0.5 + local * float2(0.5, -0.5) / region.extents_moisture.xy;
                rain_multiplier = qcm_weather_projection_channel(uv, projected.precipitation_transform,
                    projected.precipitation_mask.xyz, projected.precipitation_projection.x);
            }
        }
        // CS8F06 %234–%242 / %412–%414 and MP 0879d047 / 0879d0b7.
        const float accumulation = (flags & 1u) != 0u ? saturate((region.rain.y + (rain_multiplier - 1.0)) * 2.0) : 0.0;
        wetness += accumulation * rain_weight;
        rain += region.rain.x * rain_multiplier * rain_weight;
        float wetness_multiplier = 1.0;
        if (index < wetness_projected_count && base_weight > 0.0) {
            const EngineClassifiedWeatherVolume projected = engine_map_classified_volume(index);
            if (projected.wetness_projection.y != 0.0) {
                const float2 uv = 0.5 + local * float2(0.5, -0.5) / region.extents_moisture.xy;
                // CS8F06 %295–%322 为基底湿润选择首图 R 或 G。
                wetness_multiplier = qcm_weather_projection_channel(
                    uv, projected.transform, projected.wetness_mask.xyz, projected.wetness_projection.x);
            }
        }
        base_wetness += region.extents_moisture.z * (base_weight * wetness_multiplier);
        if ((uint(region.rain.w) & 2u) != 0u && base_weight > 0.0) {
            float multiplier = 1.0;
            if (index < projected_count) {
                const EngineClassifiedWeatherVolume projected = engine_map_classified_volume(index);
                if (projected.puddle.z != 0.0) {
                    const float2 uv = 0.5 + local * float2(0.5, -0.5) / region.extents_moisture.xy;
                    // CS8F06 %303–%327 为积水选择首图通道。
                    multiplier = qcm_weather_projection_channel(
                        uv, projected.transform, projected.puddle_mask.xyz, projected.puddle.y);
                }
            }
            puddles += region.center_edge_puddle.w * multiplier * base_weight;
        }
        if (max(rain_budget, base_budget) <= 0.0) {
            break;
        }
    }
    return saturate(float3(saturate(wetness + base_wetness) + base_budget * global_wetness, rain,
        saturate(puddles) + base_budget * global_puddles));
}

/** @brief 重放原最近天气页的双线性查找，不依赖反馈页的跨帧驻留。 */
float3 qcm_regional_rain_at(Surface surface, float3 source_position, float global_wetness) {
    const uint count = engine_map_regional_rain_count();
    const uint channels = count == 0u ? 0u : uint(engine_map_regional_rain_volume(0).rain.w);
    const bool regional_rain = (channels & 1u) != 0u;
    const bool regional_wetness = (channels & 5u) != 0u;
    const bool regional_puddles = (channels & 2u) != 0u;
    const float global_puddles = frame.map_time.y;
    if (channels == 0u) {
        const float visibility = global_puddles > 0.0 ? qcm_map_weather_visibility(surface, source_position, true) : 1.0;
        return float3(global_wetness, 0.0, global_puddles * visibility);
    }
    // CS %50–%63 与 PSB2DFC2 %3475–%3617：512 来源单位分成 16 格，
    // 18 纹素页保留一圈边界。这里直接求四个原格心。
    const float visibility = qcm_map_weather_visibility(surface, source_position, true);
    if (visibility == 0.0) {
        return float3(regional_wetness ? 0.0 : global_wetness, 0.0, 0.0);
    }
    const float2 texel = source_position.xy / 32.0 - 0.5;
    const float2 center = (floor(texel) + 0.5) * 32.0;
    const float2 blend = frac(texel);
    const float3 a = lerp(qcm_regional_rain_texel(center, global_wetness, global_puddles, count),
        qcm_regional_rain_texel(center + float2(32.0, 0.0), global_wetness, global_puddles, count), blend.x);
    const float3 b = lerp(qcm_regional_rain_texel(center + float2(0.0, 32.0), global_wetness, global_puddles, count),
        qcm_regional_rain_texel(center + 32.0, global_wetness, global_puddles, count), blend.x);
    // PSB2DFC2 %3881–%3894：各区域通道经过同一逐像素遮挡。
    const float3 amount = lerp(a, b, blend.y) * visibility;
    return float3(regional_wetness ? amount.x : global_wetness, regional_rain ? amount.y : 0.0,
        regional_puddles ? amount.z : global_puddles * visibility);
}

/** @brief 用 PSB2DFC2 %7518–%7758 的 Source68 四样本预览近景雨滴扰动。
 * @note 当前使用 PS6E91 已核对的基底湿度阈值，尚未接入原积水遮罩。
 */
float3 qcm_regional_rain_normal(Surface surface, float3 normal, uint surface_type, float3 source_position,
    float wetness, float strength) {
    if (!engine_map_surface_rain_available() || strength <= 0.0 || (surface_type >= 1u && surface_type <= 10u)) {
        return normal;
    }
    const float3 source_up = normalize(engine_column4(frame.model, 2).xyz);
    const float slope = saturate(dot(normalize(surface.world_normal), source_up));
    const float falloff = qcm_map_weather_falloff(source_position);
    const float excess = saturate(wetness - asfloat(0x3e99999au));
    if (slope <= 0.65 || falloff <= 0.0 || excess <= 0.0) {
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
