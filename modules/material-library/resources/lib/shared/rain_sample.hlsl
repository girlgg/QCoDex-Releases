/** @brief FF24 Source54 与 FF25 Source68 共用的单个原雨滴样本响应。 */
float2 rain_drop_sample(float4 encoded, float phase, float density) {
    const float period = exp2((1.0 - density) * 8.0);
    const float ratio = ((phase + encoded.a) + encoded.a * period) / period;
    const float remainder = (ratio >= 0.0 ? 1.0 : -1.0) * frac(abs(ratio)) * period;
    const float age = remainder <= 1.0 ? frac(remainder) : 0.0;
    const float offset_age = age - 1.0;
    const float angle = clamp((offset_age + encoded.r) * 8.0, 0.0, 4.0) * asfloat(0x40490fdbu);
    const float amplitude = (saturate(1.0 - age) * encoded.r) * offset_age * sin(angle);
    return (encoded.gb * 2.0 - 1.0) * amplitude;
}
