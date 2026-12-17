
// FF24、COD25 静态 PCF_OFFSETS_8 与 COD26 展开的同一序列。
static const float2 ff_offsets[8] = {
    float2(-0.7071, 0.7071), float2(0,-0.875), float2(0.5303,0.5303), float2(-0.625,0),
    float2(0.3536,-0.3536), float2(0,0.375), float2(-0.1768,-0.1768), float2(0.125,0)
};

float ff_spot_filter(Texture2D<float> depth, float4x4 clip, float3 position, float width) {
    float4 p = mul(clip, float4(position, 1.0));
    if (p.w <= 0.0 || p.z <= 0.0 || p.z > p.w || any(abs(p.xy) >= p.w)) return 1.0;
    uint w, h;
    depth.GetDimensions(w,h);
    float2 uv = p.xy / p.w * float2(0.5,-0.5) + 0.5;
    float2 size = float2(w,h);
    float2 texel = rcp(size);
    float reference = p.z / p.w + 1.0 / 65535.0;
    float2 radius = texel;
#ifndef FF24
    // 独立正方形投影页。用该页自己的投影常量还原接收与平均遮挡的轴向距离。
    if (width > 0.0) {
        float half_width = 0.5 * length(clip[0].xyz) * width;
        float2 search = max(texel, half_width / p.w);
        float count = 0.0, sum = 0.0;
        [unroll] for (uint k = 0; k < 8; ++k) {
            float2 coord = clamp(uv + ff_offsets[k] * search, texel * 0.5, 1.0 - texel * 0.5);
            float z = depth.Load(int3(coord * size, 0));
            if (reference < z) {
                sum += z;
                count += 1.0;
            }
        }
        if (count == 0.0) return 1.0;
        float a = dot(clip[2].xyz, clip[3].xyz);
        float b = clip[2].w - a * clip[3].w;
        float occluder = b / (sum / count - a);
        if (occluder > 0.0) {
            radius = max(texel, (p.w - occluder) / occluder * (half_width / p.w));
        }
    }
#endif
    float visibility = 0.0;
    [unroll] for (uint i = 0; i < 8; ++i) {
        float2 coord = clamp(uv + ff_offsets[i] * radius, texel * 0.5, 1.0 - texel * 0.5);
        visibility += depth.SampleCmpLevelZero(ff_sun_compare, coord, reference);
    }
    return visibility * 0.125;
}
