#ifdef QCODEX_PROJECTED_SUN
[[vk::binding(QCODEX_PROJECTED_SUN, 0)]] StructuredBuffer<uint4> projected_sun_depth;

// 原 World 根表的每棵树保留各自的深度区间。取最近的正深度，并保留矩编码的合并区间。
float3 projected_sun_sample(float2 uv, float stop_depth, bool read_depth = true) {
    const uint4 shape = projected_sun_depth[3];
    const float2 pixel = uv * float(shape.x);
    const uint2 texel = uint2(pixel);
    const uint2 tile = texel / shape.y;
    const float2 local = frac(pixel / float(shape.y));
    const uint4 roots = projected_sun_depth[4 + tile.y * shape.z + tile.x];
    uint total, stride;
    projected_sun_depth.GetDimensions(total, stride);
    const uint nodes = total - shape.w;
    float3 sampled_depth = float3(-1e30, 1e30, -1e30);
    for (uint layer = 0; layer < 4; ++layer) {
        if (roots[layer] == 0 || roots[layer] >= nodes) {
            continue;
        }
        const uint4 tree = projected_sun_depth[shape.w + roots[layer]];
        const float2 range = asfloat(tree.yz);
        sampled_depth.y = min(sampled_depth.y, range.y);
        sampled_depth.z = max(sampled_depth.z, range.x + range.y);
        if (!read_depth) {
            continue;
        }
        uint node = tree.x;
        int bit = firstbithigh(tree.w) - 1;
        for (uint step = 0; step <= 10 && node < nodes; ++step) {
            const uint4 entry = projected_sun_depth[shape.w + node];
            if ((entry.x & 0x80000000u) != 0u) {
                float depth = asfloat(entry.y);
                if ((entry.x & 0x40000000u) != 0u) {
                    const float numerator = asfloat(entry.w) - dot(asfloat(entry.yz), local);
                    const float denominator = asfloat(entry.x & 0x3fffffffu);
                    depth = denominator > 0.0 ? saturate(numerator / denominator) : float(numerator > 0.0);
                }
                if (depth > 0.0) {
                    sampled_depth.x = max(sampled_depth.x, mad(depth, range.x, range.y));
                    if (sampled_depth.x > stop_depth) {
                        return sampled_depth;
                    }
                }
                break;
            }
            const uint2 quadrant = bit < 0 ? 0u : (texel >> uint(bit)) & 1u;
            node = entry[quadrant.x | (quadrant.y << 1)];
            --bit;
        }
    }
    return sampled_depth;
}

float2 projected_sun_uv(float3 source_position) {
    const float4 position = float4(source_position, 1.0);
    return float2(dot(asfloat(projected_sun_depth[0]), position), dot(asfloat(projected_sun_depth[1]), position));
}

// World 深度树只适用于源光线和实际覆盖的区域。
bool projected_sun_coordinates(float3 source_position, float3 source_light, out float2 uv, out float receiver) {
    const float4 z = asfloat(projected_sun_depth[2]);
    uv = projected_sun_uv(source_position);
    receiver = min(dot(z, float4(source_position, 1.0)), 1.0);
    return dot(normalize(z.xyz), source_light) >= 0.99999 && all(uv >= 0.0) && all(uv < 1.0);
}
#endif
