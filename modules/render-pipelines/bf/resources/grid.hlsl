// 661db3d8 %54..88。探针系数图已在 bfProbeCoefficients 对一次项乘二，
// 这里只把四个基函数的 RGBA 排列转回按 R、G、B、外部系数分开的四个向量。
[[vk::binding(0, 0)]] StructuredBuffer<uint4> sources;
[[vk::binding(1, 0)]] StructuredBuffer<uint> destinations;
[[vk::binding(2, 0)]] Texture2D<float4> coefficients;
[[vk::binding(3, 0)]] RWTexture2D<float4> atlas;
[[vk::binding(4, 0)]] StructuredBuffer<uint> interpolation;

uint2 gridPixel(uint index) {
    return uint2(4 * (index & 255), index >> 8);
}

float4 gridChannel(uint2 pixel, uint channel) {
    return float4(coefficients.Load(int3(pixel, 0))[channel],
                  coefficients.Load(int3(pixel + uint2(1, 0), 0))[channel],
                  coefficients.Load(int3(pixel + uint2(2, 0), 0))[channel],
                  coefficients.Load(int3(pixel + uint2(3, 0), 0))[channel]);
}

void scatterChannel(uint first, uint count, uint channel, float4 value) {
    for (uint i = 0; i < count; ++i) {
        atlas[gridPixel(destinations[first + i]) + uint2(channel, 0)] = value;
    }
}

[numthreads(64, 1, 1)]
void bfGridTransfer(uint3 id : SV_DispatchThreadID) {
    uint count, stride;
    sources.GetDimensions(count, stride);
    if (id.x >= count) {
        return;
    }
    uint4 src = sources[id.x];
    uint2 pixel = gridPixel(src.x) + uint2(0, src.y);
    [unroll]
    for (uint j = 0; j < 4; ++j) {
        scatterChannel(src.z, src.w, j, gridChannel(pixel, j));
    }
}

float4 gridPlane(uint base, float2 f, uint channel) {
    uint2 p = gridPixel(base) + uint2(channel, 0);
    return lerp(lerp(atlas[p], atlas[p + uint2(4, 0)], f.x),
                lerp(atlas[p + uint2(32, 0)], atlas[p + uint2(36, 0)], f.x), f.y);
}

// a3f8d78c 与 ed16974f。相邻两层分别求地址，砖内 z=3 到 4 时跨行。
[numthreads(64, 1, 1)]
void bfGridInterpolate(uint3 id : SV_DispatchThreadID) {
    uint count, stride;
    interpolation.GetDimensions(count, stride);
    uint at = id.x * 6;
    if (at >= count) {
        return;
    }
    uint base = interpolation[at];
    float3 f = asfloat(uint3(interpolation[at + 1], interpolation[at + 2], interpolation[at + 3]));
    [unroll]
    for (uint j = 0; j < 4; ++j) {
        float4 value;
        if (base == 0xffffffffu) {
            value = gridChannel(uint2(0, 0), j);
        } else {
            value = lerp(gridPlane(base, f.xy, j), gridPlane(base + 64, f.xy, j), f.z);
        }
        scatterChannel(interpolation[at + 4], interpolation[at + 5], j, value);
    }
}
