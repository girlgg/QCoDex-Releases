/** @brief 原生 saturate 对折叠区间的计算在端点处返回零。 */
float weathering_ramp(float value, float2 range) {
    return range.x == range.y ? (value > range.x ? 1.0 : 0.0) : saturate((value - range.x) / (range.y - range.x));
}

float weathering_curve(float value, float2 range) {
    const float t = weathering_ramp(value, range);
    return t * t * (3.0 - 2.0 * t);
}

float weathering_noise(float noise, float4 coefficients) {
    return saturate((coefficients.x * noise * noise + coefficients.z) * noise +
        coefficients.y * noise * noise + coefficients.w);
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
