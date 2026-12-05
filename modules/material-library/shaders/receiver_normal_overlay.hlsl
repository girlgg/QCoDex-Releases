/** @brief 地表主轴优先级在绝对值相等时依序为 Z、Y、X。 */
uint receiver_normal_face(float3 source_normal) {
    const float3 magnitude = abs(source_normal);
    if (magnitude.z >= max(magnitude.x, magnitude.y)) {
        return source_normal.z >= 0.0 ? 4u : 5u;
    }
    if (magnitude.y >= magnitude.x) {
        return source_normal.y >= 0.0 ? 2u : 3u;
    }
    return source_normal.x >= 0.0 ? 0u : 1u;
}

/** @brief 按接收面的固定正负主轴分组，投影覆层法线到可直接混合的两个通道。 */
float3x3 receiver_normal_basis(uint face) {
    const float axis_sign = (face & 1u) == 0u ? 1.0 : -1.0;
    if (face < 2u) {
        return float3x3(0, 0, -axis_sign, 0, -1, 0, axis_sign, 0, 0);
    }
    if (face < 4u) {
        return float3x3(1, 0, 0, 0, 0, axis_sign, 0, axis_sign, 0);
    }
    return float3x3(axis_sign, 0, 0, 0, -1, 0, 0, 0, axis_sign);
}

float2 receiver_normal_encode(float3 normal, float3x3 basis) {
    return mul(basis, normal).xy * 0.5 + 0.5;
}

float3 receiver_normal_decode(float2 encoded, float3x3 basis) {
    const float2 xy = encoded * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    return normalize(mul(transpose(basis), float3(xy, z)));
}
