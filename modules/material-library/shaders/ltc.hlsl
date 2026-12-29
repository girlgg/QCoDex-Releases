/** @brief 采样按源行序上传的 LTC 层，保留半像素中心和钳位边缘。 */
float4 map_area_sample(uint base, uint side, float2 uv) {
    const float2 pixel = clamp(uv * float(side) - 0.5, 0.0, float(side - 1));
    const uint2 low = uint2(pixel);
    const uint2 high = min(low + 1u, side - 1u);
    const float2 weight = pixel - float2(low);
    const float4 top = lerp(map_area_lookup[base + low.y * side + low.x],
        map_area_lookup[base + low.y * side + high.x], weight.x);
    const float4 bottom = lerp(map_area_lookup[base + high.y * side + low.x],
        map_area_lookup[base + high.y * side + high.x], weight.x);
    return lerp(top, bottom, weight.y);
}

float3 map_area_transform(float3 direction, float3 tangent, float3 bitangent, float3 normal, float4 m) {
    const float3 local = float3(dot(direction, tangent), dot(direction, bitangent), dot(direction, normal));
    return float3(local.x * m.x + local.z * m.z, local.y, local.x * m.y + local.z * m.w);
}

/** @brief 对单位端点之间的原始矩形积分边求有向向量。 */
float3 map_area_rectangle_edge(float3 a, float3 b) {
    const float cosine = dot(a, b);
    const float x = abs(cosine);
    const float rational = ((0.014520600438117981 * x + 0.49651551246643066) * x + 0.8543984889984131) /
        ((x + 4.161672592163086) * x + 3.4175939559936523);
    const float edge = cosine > 0.0 ? rational : 0.5 * rsqrt(max(1.0 - cosine * cosine, 1.0e-7)) - rational;
    return cross(a, b) * edge;
}

/** @brief 依原始顶点顺序积分仅向正面发光的 LTC 矩形。 */
float map_area_rectangle_integral(float3 a, float3 b, float3 c, float3 d) {
    const float3 na = normalize(a);
    const float3 nb = normalize(b);
    const float3 nc = normalize(c);
    const float3 nd = normalize(d);
    const float3 edge = map_area_rectangle_edge(na, nb) + map_area_rectangle_edge(nb, nc) +
        map_area_rectangle_edge(nc, nd) + map_area_rectangle_edge(nd, na);
    const float magnitude = length(edge);
    return max(0.0, (magnitude * magnitude + edge.z) / (1.0 + magnitude));
}
