float qcm_weather_mask_load(uint3 mask, int2 texel) {
    const uint2 xy = uint2(clamp(texel, 0, int2(mask.yz) - 1));
    const uint address = mask.x + xy.y * mask.y + xy.x;
    const uint word = engine_map_classified_mask_word(address & ~3u);
    return float((word >> (8u * (address & 3u))) & 255u) / 255.0;
}

float qcm_weather_projection_channel(float2 local_uv, float4 transform, uint3 mask, float border) {
    const float2 uv = (local_uv - transform.zw) * transform.xy;
    if (mask.y == 0u || any(uv < 0.0) || any(uv > 1.0)) {
        return border;
    }
    const float2 texel = uv * float2(mask.yz) - 0.5;
    const int2 base = int2(floor(texel));
    const float2 f = frac(texel);
    const float a = lerp(qcm_weather_mask_load(mask, base),
        qcm_weather_mask_load(mask, base + int2(1, 0)), f.x);
    const float b = lerp(qcm_weather_mask_load(mask, base + int2(0, 1)),
        qcm_weather_mask_load(mask, base + int2(1, 1)), f.x);
    return lerp(a, b, f.y);
}
