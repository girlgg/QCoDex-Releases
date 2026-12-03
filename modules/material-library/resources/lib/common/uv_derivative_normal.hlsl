/** @brief 利用已经计算的粗导数恢复方向，对选页后的每个像素保留同一组导数。 */
float3 uv_derivative_normal_from_gradients(float3 normal, float3 normal_map, float2 dx_uv, float2 dy_uv,
    float3 dx_position, float3 dy_position, bool normalize_direction) {
    if (all(abs(dx_uv) <= 1.0e-6) || all(abs(dy_uv) <= 1.0e-6)) {
        return normal;
    }

    float3 tangent_dx = cross(dy_position, normal);
    float3 tangent_dy = cross(normal, dx_position);
    float3 u = tangent_dx * dx_uv.x + tangent_dy * dy_uv.x;
    float3 v = tangent_dx * dx_uv.y + tangent_dy * dy_uv.y;
    float extent = max(dot(u, u), dot(v, v));
    if (extent <= 0.0) {
        return normal;
    }
    const float3 direction = (v * normal_map.y - u * normal_map.x) * rsqrt(extent) + normal * normal_map.z;
    return normalize_direction ? normalize(direction) : direction;
}

/** @brief 按原生位置和 UV 的粗导数恢复方向。 */
float3 uv_derivative_normal(float3 position, float3 normal, float2 uv, float3 normal_map, bool normalize_direction) {
    return uv_derivative_normal_from_gradients(normal, normal_map, ddx_coarse(uv), ddy_coarse(uv),
        ddx_coarse(position), ddy_coarse(position), normalize_direction);
}

float3 uv_derivative_normal(float3 position, float3 normal, float2 uv, float3 normal_map) {
    return uv_derivative_normal(position, normal, uv, normal_map, true);
}
