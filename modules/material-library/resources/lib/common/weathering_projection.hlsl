/** @brief 原生 saturate 对折叠区间的计算在端点处返回零。 */
float weathering_ramp(float value, float2 range) {
    return range.x == range.y ? (value > range.x ? 1.0 : 0.0) : saturate((value - range.x) / (range.y - range.x));
}

float weathering_curve(float value, float2 range) {
    const float t = weathering_ramp(value, range);
    return t * t * (3.0 - 2.0 * t);
}

/** @brief 关闭附加高度衰减时，非零原始阈值生成独立的近地覆盖。 */
float weathering_near_height(float source_y, float threshold) {
    return threshold > 0.0 ? 1.0 - saturate(source_y / (threshold + 0.0001)) : 0.0;
}

float weathering_noise(float noise, float4 coefficients) {
    return saturate((coefficients.x * noise * noise + coefficients.z) * noise +
        coefficients.y * noise * noise + coefficients.w);
}

/** @brief 采样原局部表面的两套磨损颜色表，表内各段采用原线性插值。 */
float3 weathering_wear_color(float selector, float layer_weight) {
    const float3 light_colors[4] = { float3(0.752942204, 0.597201824, 0.278894305),
        float3(0.501076102, 0.564288974, 0.677306592), float3(0.404528826, 0.193847865, 0.030375596),
        float3(0.021219011, 0.015996294, 0.009721218) };
    const float3 dark_colors[4] = { float3(0.018478472, 0.019836973, 0.022724258),
        float3(0.049683336, 0.047347188, 0.061912917), float3(0.063010022, 0.072271854, 0.080219828),
        float3(0.088655591, 0.10224174, 0.122138776) };
    const float index = saturate(selector) * 3.0;
    const uint first = min(uint(index), 3u);
    const uint next = min(first + 1u, 3u);
    const float fraction = frac(index);
    return lerp(lerp(dark_colors[first], dark_colors[next], fraction),
        lerp(light_colors[first], light_colors[next], fraction), layer_weight);
}

/** @brief 使用原始高度、法线 Y、世界噪声及 UV 蒙版得到投影天气覆盖。 */
float weathering_coverage(float source_y, float normal_y, float noise, float uv_mask, float4 coefficients,
    float2 height_range, float2 coverage_range, float bias) {
    const float height = weathering_curve(source_y, float2(0.0, height_range.x));
    const float slope = height * saturate(0.5 + 0.5 * normal_y);
    const float noise_mask = lerp(weathering_noise(noise, coefficients), 1.0,
        weathering_curve(slope, float2(height_range.y, 1.0)));
    return saturate(weathering_curve(slope, coverage_range) * noise_mask + bias) * uv_mask;
}

float3 weathering_color(float red, float3 tint) {
    return saturate(2.0 * sqrt(red) * tint);
}

/** @brief 将原始 BA 法线的局部增量投到原始几何法线的世界投影基。 */
float3 weathering_normal(float3 n, float2 packed_ba, float amount) {
    const float2 tangent_xy = packed_ba * 2.0 - 1.0;
    const float tangent_z = sqrt(saturate(1.0 - dot(tangent_xy, tangent_xy)));
    const float3 tangent = float3(n.z * n.z + n.y * n.y, -n.x * n.y, -n.x * n.z);
    const float3 bitangent = float3(0.0, n.z, -n.y);
    const float3 tangent_delta = float3(tangent_xy, tangent_z - 1.0);
    return normalize(n + amount *
        (tangent * tangent_delta.x + bitangent * tangent_delta.y + n * tangent_delta.z));
}
