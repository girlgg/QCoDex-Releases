struct FFSunFrame {
    column_major float4x4 clip;
    uint2 light;
    float width_scale;
    float mip_factor;
    uint sample_phase;
    uint dither;
    float2 extent;
};
[[vk::binding(113, 0)]] ConstantBuffer<FFSunFrame> ff_sun;
[[vk::binding(114, 0)]] Texture2D<float> ff_sun_depth;
[[vk::binding(115, 0)]] SamplerComparisonState ff_sun_compare;

#ifndef FF_CASCADES
#define FF_CASCADES 1
#endif
#if FF_CASCADES >= 2
[[vk::binding(121, 0)]] ConstantBuffer<FFSunFrame> ff_middle;
[[vk::binding(122, 0)]] Texture2D<float> ff_middle_depth;
#endif
#if FF_CASCADES >= 3
[[vk::binding(123, 0)]] ConstantBuffer<FFSunFrame> ff_near;
[[vk::binding(124, 0)]] Texture2D<float> ff_near_depth;
#endif

// 普通太阳可见性每轴两次线性比较。保留原版正权重倒数近似，精确除法会移动采样点。
float2 ff_sun_reciprocal(float2 weight) {
    return asfloat(0x7ef311c2u - asuint(weight));
}

float ff_sun_filter(Texture2D<float> shadow, float2 uv, float reference) {
    uint width, height;
    shadow.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 texel = 1.0 / size;
    float2 p = uv * size + 0.5;
    float2 base = floor(p);
    float2 phase = p - base;
    float2 w0 = 3.0 - 2.0 * phase;
    float2 w1 = 1.0 + 2.0 * phase;
    float2 r = (2.0 - phase) * ff_sun_reciprocal(w0);
    float2 s = phase * ff_sun_reciprocal(w1);

    // 两对样点覆盖 base-2 至 base+1。FF24 依赖比较采样器的边缘夹取。
#ifdef FF24
    float2 center = base - 0.5;
    float2 lo = (center + (r - 1.0)) * texel;
    float2 hi = (center + (s + 1.0)) * texel;
#else
    float2 lo = saturate((base - 1.5 + r) * texel);
    float2 hi = saturate((base + 0.5 + s) * texel);
#endif
    float c00 = shadow.SampleCmpLevelZero(ff_sun_compare, lo, reference);
    float c10 = shadow.SampleCmpLevelZero(ff_sun_compare, float2(hi.x, lo.y), reference);
    float c01 = shadow.SampleCmpLevelZero(ff_sun_compare, float2(lo.x, hi.y), reference);
    float c11 = shadow.SampleCmpLevelZero(ff_sun_compare, hi, reference);
    float row0 = c00 * w0.x + c10 * w1.x;
    float row1 = c01 * w0.x + c11 * w1.x;
    return (row0 * w0.y + row1 * w1.y) * (1.0 / 16.0);
}

// 预通道以两个八位分量保存几何法线。加一为没有接收面的样本保留零值。
float ff_pack_normal(float3 normal) {
    float2 p = normal.xy / max(dot(abs(normal), 1.0.xxx), 1e-8);
    if (normal.z < 0.0) {
        p = (1.0 - abs(p.yx)) * select(p >= 0.0, 1.0.xx, -1.0.xx);
    }
    float2 bytes = round(p * 127.5 + 127.5);
    return 1.0 + bytes.x + bytes.y * 256.0;
}

float3 ff_unpack_normal(float packed) {
    uint value = uint(packed) - 1u;
    float2 p = float2(value & 255u, value >> 8) * (2.0 / 255.0) - 1.0;
    float3 n = float3(p, 1.0 - abs(p.x) - abs(p.y));
    n.xy -= sign(p) * max(-n.z, 0.0);

    return normalize(n);
}

#ifdef FF24
float ff_sun_angle_bias(float packed) {
    // 普通首级倍率为一，反向正交投影的深度行与太阳方向平行。
    float cosine = dot(ff_unpack_normal(packed), normalize(ff_sun.clip[2].xyz));
    return (1.0 - abs(cosine)) * (1.0 / 65536.0);
}
#endif

#ifdef FF_TRANSMISSION
[[vk::binding(134,0)]] Texture2D<float4> ff_sun_trans;
#if FF_CASCADES >= 2
[[vk::binding(135,0)]] Texture2D<float4> ff_middle_trans;
#endif
#if FF_CASCADES >= 3
[[vk::binding(136,0)]] Texture2D<float4> ff_near_trans;
#endif

// 太阳和局部灯共享奇次基函数。静态预览的深度区间为完整 [0,1]。
float ff_transmitted(Texture2D<float4> coefficients, float4 p, bool local) {
    if (p.w <= 0.0 || p.z <= 0.0 || p.z > p.w || any(abs(p.xy) >= p.w)) return 1.0;
    float4 angle = (1.0 - p.z / p.w) * float4(1,3,5,7) * 0.785398163;
    float4 basis = cos(angle) * sin(angle) * float4(2.481532,0.665661,0.239638,0.0506435);
    uint w,h;
    coefficients.GetDimensions(w,h);
    float2 xy = (p.xy / p.w * float2(0.5,-0.5) + 0.5) * float2(w,h) - 0.5;
    int2 base = int2(floor(xy));
    float4 optical;
    [unroll] for (uint i = 0; i < 4; ++i) {
        int2 texel = clamp(base + int2(i & 1u,i >> 1u), 0, int2(w,h) - 1);
        optical[i] = dot(coefficients.Load(int3(texel,0)), basis);
    }
    if (local) return dot(saturate(exp(-optical)), 0.25.xxxx);
    float2 phase = frac(xy);
    float2 rows = lerp(optical.xz, optical.yw, phase.x);
    return saturate(exp(-lerp(rows.x, rows.y, phase.y)));
}
#endif

float ff_sun_level(Texture2D<float> shadow, float4x4 projection, float3 position, float packed,
                   uint level, out float weight) {
    float3 projected = mul(projection, float4(position, 1.0)).xyz;
    float2 uv = projected.xy * float2(0.5, -0.5) + 0.5;
    weight = 0.0;
    if (any(uv < 0.0) || any(uv > 1.0) || projected.z < 0.0 || projected.z > 1.0) return 1.0;
    // 预览无时序噪声，以连续权重混合相邻级。最外级完整保留。
    float2 edge = abs(uv * 2.0 - 1.0);
    weight = level == 0 ? 1.0 : saturate(8.0 * (1.0 - max(edge.x, edge.y)));
#ifdef FF24
    projected.z += ff_sun_angle_bias(packed) * float(1u << (FF_CASCADES - 1u - level));
    const float offset = 1.0 / 16384.0;
#else
    const float offset = 1.0 / 65535.0;
#endif
    float visibility = ff_sun_filter(shadow, uv, max(projected.z, 0.0) + offset);
#ifdef FF_TRANSMISSION
#if FF_CASCADES >= 3
    if (level == 2) return visibility * ff_transmitted(ff_near_trans, float4(projected, 1), false);
#endif
#if FF_CASCADES >= 2
    if (level == 1) return visibility * ff_transmitted(ff_middle_trans, float4(projected, 1), false);
#endif
    visibility *= ff_transmitted(ff_sun_trans, float4(projected, 1), false);
#endif
    return visibility;
}

float ff_sun_visibility(float3 position, float packed) {
    if (ff_sun.light.x == 0u) return 1.0;
    float weight;
    float value = 0.0;
    float remaining = 1.0;
#if FF_CASCADES >= 3
    float inner = ff_sun_level(ff_near_depth, ff_near.clip, position, packed, 2, weight);
    if (weight == 1.0) return inner;
    value = inner * weight;
    remaining -= weight;
#endif
#if FF_CASCADES >= 2
    float middle = ff_sun_level(ff_middle_depth, ff_middle.clip, position, packed, 1, weight);
    value += middle * weight * remaining;
    remaining *= 1.0 - weight;
    if (remaining == 0.0) return value;
#endif
    return value + remaining * ff_sun_level(ff_sun_depth, ff_sun.clip, position, packed, 0, weight);
}
