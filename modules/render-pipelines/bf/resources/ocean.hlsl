// BF6 27309814，WaterOceanDispersionCs 9e132eef。视图秒数只用于指定预览采样时刻。
[[vk::binding(0, 0)]] cbuffer SpectrumParameters {
    uint side;
    float inverseTile;
};
[[vk::binding(1, 0)]] cbuffer PreviewClock {
    float4 viewRows[99];
};
[[vk::binding(2, 0)]] Texture2D<float2> initial;
[[vk::binding(3, 0), vk::image_format("rg32f")]] RWTexture2D<float2> waveX;
[[vk::binding(4, 0), vk::image_format("rg32f")]] RWTexture2D<float2> waveY;
[[vk::binding(5, 0), vk::image_format("rg32f")]] RWTexture2D<float2> waveZ;

float2 rotateWave(float2 h, float2 cs) {
    return float2(cs.x*h.x - cs.y*h.y, cs.x*h.y + cs.y*h.x);
}

[numthreads(16, 16, 1)]
void bfOceanDispersion(uint3 id : SV_DispatchThreadID) {
    uint2 p = id.xy;
    if (p.x >= side || p.y > side/2) {
        return;
    }
    uint2 q = (side - p) & (side - 1);
    float2 f = 2.0 * float2(p) - float(side);
    float k = length(f * 3.141592741 * inverseTile);
    float cycles = sqrt(9.8 * k) * 0.159154937 * viewRows[96].y;
    float2 cs;
    sincos(sign(cycles) * frac(abs(cycles)) * 6.283185482, cs.y, cs.x);
    float2 h = rotateWave(initial[p], cs) + rotateWave(initial[q], cs) * float2(1, -1);
    float2 direction = -f / (length(f) + 1e-5);
    float2 x = float2(-h.y, h.x) * direction.x;
    float2 z = float2(-h.y, h.x) * direction.y;
    waveX[p] = x;
    waveY[p] = h;
    waveZ[p] = z;
    if (q.y != p.y) {
        waveX[q] = x * float2(1, -1);
        waveY[q] = h * float2(1, -1);
        waveZ[q] = z * float2(1, -1);
    }
}

// 79388f7b。按四进制反序装入共享内存，奇数位宽的最低位留给最后一级。
[[vk::binding(6, 0), vk::image_format("rg32f")]] RWTexture2D<float2> axis;
#ifndef BF_WAVE_THREADS
#define BF_WAVE_THREADS 128
#endif
groupshared float2 scratch[516];

uint bank(uint i) {
    return (i >> 2) + (i & 3) * 129;
}

float2 twiddle(float2 h, float angle) {
    float2 cs;
    sincos(angle, cs.y, cs.x);
    return rotateWave(h, cs);
}

[numthreads(BF_WAVE_THREADS, 1, 1)]
void bfOceanTransform(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    uint bits = firstbithigh(side);
    uint odd = bits & 1;
    for (uint i = lane; i < side; i += BF_WAVE_THREADS) {
        uint index = i >> odd;
        uint reversed = 0;
        for (uint d = 0; d < bits/2; ++d) {
            reversed = (reversed << 2) | (index & 3);
            index >>= 2;
        }
        reversed |= (i & odd) << (bits - 1);
#ifdef BF_WAVE_COLUMNS
        scratch[bank(reversed)] = axis[uint2(group.x, i)];
#else
        scratch[bank(reversed)] = axis[uint2(i, group.x)] * float2(1, -1);
#endif
    }
    GroupMemoryBarrierWithGroupSync();
    for (uint m = 1; m <= side/4; m *= 4) {
        for (uint j = lane; j < side/4; j += BF_WAVE_THREADS) {
            uint offset = j & (m - 1);
            uint base = (j - offset) * 4 + offset;
            float angle = (6.283185482 / (4 * m)) * offset;
            float2 a = scratch[bank(base)];
            float2 b = twiddle(scratch[bank(base + m)], angle);
            float2 c = twiddle(scratch[bank(base + 2*m)], angle*2);
            float2 d = twiddle(scratch[bank(base + 3*m)], angle*3);
            float2 ib = float2(-b.y, b.x);
            float2 id = float2(-d.y, d.x);
            scratch[bank(base)] = a + b + c + d;
            scratch[bank(base + m)] = a + ib - c - id;
            scratch[bank(base + 2*m)] = a - b + c - d;
            scratch[bank(base + 3*m)] = a - ib - c + id;
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (odd != 0) {
        for (uint j = lane; j < side/2; j += BF_WAVE_THREADS) {
            float2 a = scratch[bank(j)];
            float2 b = twiddle(scratch[bank(j + side/2)], (6.283185482 / side) * j);
            scratch[bank(j)] = a + b;
            scratch[bank(j + side/2)] = a - b;
        }
        GroupMemoryBarrierWithGroupSync();
    }
    for (uint i = lane; i < side; i += BF_WAVE_THREADS) {
        float2 h = scratch[bank(i)];
#ifdef BF_WAVE_COLUMNS
        axis[uint2(group.x, i)] = float2(h.x, -h.y);
#else
        axis[uint2(i, group.x)] = float2(h.x, 0);
#endif
    }
}

// 2aa0defc，三个实部按棋盘符号还原频谱中心偏移，未归一化。
[[vk::binding(7, 0)]] Texture2D<float2> resultX;
[[vk::binding(8, 0)]] Texture2D<float2> resultY;
[[vk::binding(9, 0)]] Texture2D<float2> resultZ;
[[vk::binding(10, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> displacement;

float4 oceanHalf(float4 value) {
    return f16tof32(f32tof16(value));
}

[numthreads(16, 16, 1)]
void bfOceanMerge(uint3 id : SV_DispatchThreadID) {
    uint2 p = id.xy;
    float s = ((p.x + p.y) & 1) ? -1.0 : 1.0;
    displacement[p] = oceanHalf(float4(s * float3(resultX[p].x, resultY[p].x, resultZ[p].x), 0));
}

// 655d9c49。绑定到位移结果的当前级联，与交互水体历史分离。
[[vk::binding(11, 0)]] Texture2D<float4> currentWave;
[[vk::binding(12, 0)]] cbuffer DifferenceParameters {
    float halfInverseStep;
    float foamThreshold;
    float foamGain;
    float halfLife;
    float gridStep;
    float thicknessScale;
    float horizontalAmplitude;
    float wavePadding;
};
[[vk::binding(13, 0), vk::image_format("rg32f")]] RWTexture2D<float2> waveHistory;
[[vk::binding(14, 0)]] Texture2D<float2> accumulated;
[[vk::binding(15, 0), vk::image_format("rgba8")]] RWTexture2D<float4> waveDifference;

uint2 wrapWave(int2 p) {
    return uint2(p) & (side - 1);
}

float3 waveNormal(int2 p, out float divergence) {
    float2 dx = currentWave[wrapWave(p + int2(1, 0))].xy - currentWave[wrapWave(p - int2(1, 0))].xy;
    float2 dz = currentWave[wrapWave(p + int2(0, 1))].yz - currentWave[wrapWave(p - int2(0, 1))].yz;
    divergence = (dx.x + dz.y) * halfInverseStep;
    return normalize(float3(-dx.y * halfInverseStep, 1, -dz.x * halfInverseStep));
}

#ifdef BF_WAVE_THICKNESS
// a3c19fc4 %60..205。采样坐标回绕，曲率对应的位置使用连续网格坐标。
float3 wavePosition(int2 p) {
    float3 h = currentWave[wrapWave(p)].xyz;
    float2 xz = gridStep * float2(p) - horizontalAmplitude * h.xz;
    return float3(xz.x, h.y, xz.y);
}

float waveRadius(int2 p, float3 origin, float3 normal) {
    float3 delta = wavePosition(p) - origin;
    float projection = dot(delta, normal);
    return projection > -0.001 ? 1000.0 : 0.5 * dot(delta, delta) / -projection;
}

float waveThickness(int2 p, float3 normal) {
    float3 origin = wavePosition(p);
    float radius = 1000;
    [unroll]
    for (int i = 2; i <= 16; i *= 2) {
        radius = min(radius, waveRadius(p - int2(i, 0), origin, normal));
        radius = min(radius, waveRadius(p + int2(i, 0), origin, normal));
        radius = min(radius, waveRadius(p - int2(0, i), origin, normal));
        radius = min(radius, waveRadius(p + int2(0, i), origin, normal));
    }
    return sqrt(saturate(thicknessScale * radius));
}
#endif

[numthreads(8, 8, 1)]
void bfOceanHistory(uint3 id : SV_DispatchThreadID) {
    int2 p = int2(id.xy);
    float divergence;
    float3 normal = waveNormal(p, divergence);
    float source = max(0.0, divergence - foamThreshold) * foamGain;
    float now = viewRows[96].y;
    float previous = viewRows[97].z;
    bool reset = asuint(viewRows[98].w) == 0 || previous > now;
    float2 history = reset ? float2(0, 0) : waveHistory[p];
    float retention = pow(0.5, (reset ? now : now - previous) / halfLife);
    float foam = source + retention * (history.x - source);
    float thickness = 1;
#ifdef BF_WAVE_THICKNESS
    thickness = 0.5 * (history.y + waveThickness(p, normal));
#endif
    waveHistory[p] = float2(foam, thickness);
}

// 先完成更新再滤波，避免同一调度内跨工作组读写相邻历史值。
[numthreads(8, 8, 1)]
void bfOceanDifference(uint3 id : SV_DispatchThreadID) {
    int2 p = int2(id.xy);
    float divergence;
    float3 normal = waveNormal(p, divergence);
    float2 a = accumulated[wrapWave(p - int2(1, 0))] + accumulated[wrapWave(p - int2(0, 1))]
             + accumulated[wrapWave(p + int2(1, 0))] + accumulated[wrapWave(p + int2(0, 1))];
    float2 b = accumulated[wrapWave(p - int2(1, 1))] + accumulated[wrapWave(p + int2(1, -1))]
             + accumulated[wrapWave(p + int2(-1, 1))] + accumulated[wrapWave(p + int2(1, 1))];
    float2 result = accumulated[p] * 0.25 + a * 0.125 + b * 0.0625;
    waveDifference[p] = float4(result.x, normal.xz * 0.5 + 0.5, result.y);
}

// WaterOceanMaxDispCs b83aa4a8。逐分量归约绝对位移，未乘实体位移系数。
[[vk::binding(16, 0)]] RWTexture2D<float4> peakWave;
[[vk::binding(17, 0)]] RWStructuredBuffer<float4> peakResult;

[numthreads(8, 8, 1)]
void bfOceanMaxDisplacement(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    peakWave.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    int3 base = int3(2 * id.xy, 0);
    float4 peak = abs(currentWave.Load(base));
    peak = max(peak, abs(currentWave.Load(base + int3(1, 0, 0))));
    peak = max(peak, abs(currentWave.Load(base + int3(0, 1, 0))));
    peak = max(peak, abs(currentWave.Load(base + int3(1, 1, 0))));
    peakWave[id.xy] = peak;
    if (width == 1) {
        peakResult[0] = peak;
    }
}

// GenerateMipmapsCs 927ba080，单层、二维、偶数边长。每个工作组最多连续生成四级。
#ifdef BF_OCEAN_LEVELS
#ifdef BF_OCEAN_DIFFERENTIAL
#define BF_OCEAN_MIP_FORMAT "rgba8"
float4 oceanMipStore(float4 value) { return value; }
#else
#define BF_OCEAN_MIP_FORMAT "rgba16f"
float4 oceanMipStore(float4 value) { return oceanHalf(value); }
#endif
[[vk::binding(18, 0), vk::image_format(BF_OCEAN_MIP_FORMAT)]] RWTexture2D<float4> oceanMip1;
#if BF_OCEAN_LEVELS >= 2
[[vk::binding(19, 0), vk::image_format(BF_OCEAN_MIP_FORMAT)]] RWTexture2D<float4> oceanMip2;
#endif
#if BF_OCEAN_LEVELS >= 3
[[vk::binding(20, 0), vk::image_format(BF_OCEAN_MIP_FORMAT)]] RWTexture2D<float4> oceanMip3;
#endif
#if BF_OCEAN_LEVELS >= 4
[[vk::binding(21, 0), vk::image_format(BF_OCEAN_MIP_FORMAT)]] RWTexture2D<float4> oceanMip4;
#endif
groupshared float4 oceanValues[64];

[numthreads(8, 8, 1)]
void bfOceanMips(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    uint width, height;
    oceanMip1.GetDimensions(width, height);
    uint2 p = min(id.xy, uint2(width, height) - 1) * 2;
    precise float4 value = (currentWave[p] + currentWave[p + uint2(1, 0)]
        + currentWave[p + uint2(0, 1)] + currentWave[p + 1]) * 0.25;
    if (id.x < width && id.y < height) {
        oceanMip1[id.xy] = oceanMipStore(value);
    }
    oceanValues[lane] = value;
    [unroll]
    for (uint i = 1; i < BF_OCEAN_LEVELS; ++i) {
        GroupMemoryBarrierWithGroupSync();
        uint stepSize = 1u << (i - 1);
        if ((lane & (9 * (2 * stepSize - 1))) == 0 && id.x < width && id.y < height) {
            value = (value + oceanValues[lane + stepSize] + oceanValues[lane + 8 * stepSize]
                + oceanValues[lane + 9 * stepSize]) * 0.25;
            oceanValues[lane] = value;
#if BF_OCEAN_LEVELS >= 2
            if (i == 1) oceanMip2[id.xy >> 1] = oceanMipStore(value);
#endif
#if BF_OCEAN_LEVELS >= 3
            if (i == 2) oceanMip3[id.xy >> 2] = oceanMipStore(value);
#endif
#if BF_OCEAN_LEVELS >= 4
            if (i == 3) oceanMip4[id.xy >> 3] = oceanMipStore(value);
#endif
        }
    }
}
#endif
