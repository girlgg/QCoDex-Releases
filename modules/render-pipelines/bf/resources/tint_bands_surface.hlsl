struct BfBandParams {
#ifdef BF_COMPACT_BANDS
    uint4 surface_words[21];
#else
    uint4 surface_words[27];
#endif
    uint4 collection_words[33];
    float3 tint_high;
    float3 tint_middle;
    float3 tint_low;
    float3 tint_color;
    uint draw_flags;
#ifdef BF_COMPACT_BANDS
    uint tint_bands_enabled;
    uint tint_by_selector;
#endif
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfBandParams> params;

// 82b2124d %30..172。色带边界严格开区间，端点与两个分界值都使用中间颜色。
BfGBuffer tintGBuffer(BfTintVertex input) {
    // 231dbb6e %24..165。省去前两行附加层参数，控制位分布在第 17..20 行。
#ifdef BF_COMPACT_BANDS
    const uint first = 0;
    uint4 flags = uint4(params.surface_words[17].w, params.surface_words[18].w,
        params.surface_words[19].w, params.surface_words[20].x);
    uint2 choices = params.surface_words[20].yz;
#else
    const uint first = 2;
    uint4 flags = params.surface_words[25];
    uint2 choices = params.surface_words[26].xy;
#endif
    uint index = min(input.selector, 7u);
    float4 base = colorMap.SampleBias(surfaceSampler, input.uv, mipBias);
    if (params.surface_words[first + index].x != 0) {
        base.rgb = dot(base.rgb, float3(0.2126, 0.7152, 0.0722)).xxx;
    }
    float4 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias);
    uint mode = flags.w;
    float coverage = mode == 0 ? packed.z : mode <= 2 ? asfloat(flags.z) : 0;
    float amount = (1 - coverage) * (flags.y != 0 ? 1 : packed.w);
    if (choices.x != 0) {
        float value = amount * 255;
        uint row = first + (value > 0 && value < 85 ? 18 : value > 170 && value < 255 ? 16 : 17);
        base.rgb *= 2 * asfloat(params.surface_words[row].xyz);
    } else {
        uint row = first + (choices.y != 0 ? 8 + index : 19);
        base.rgb = lerp(base.rgb, base.rgb * 2 * asfloat(params.surface_words[row].xyz), amount);
    }

    float3 mapped = mul(float3x3(input.rowX, input.rowY, input.rowZ), bfProjectedNormal(packed.xy));
    float a = mode == 1 ? packed.z : 1;
    float b = mode == 2 ? packed.z : 1;
    float coefficient = 0.5;
#ifndef BF_COMPACT_BANDS
    float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
    float4 c22 = asfloat(params.surface_words[22]);
    float4 c23 = asfloat(params.surface_words[23]);
    float4 c24 = asfloat(params.surface_words[24]);
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]),
        asfloat(uint2(params.surface_words[18].w, params.surface_words[19].w)),
        float4(asfloat(params.surface_words[20].w), asfloat(params.surface_words[21].w), c22.xy),
        float4(c22.zw, c23.xy), float4(c23.zw, c24.xy), c24.zwxy, params.collection_words,
        surfaceSampler, input.world, input.world.y - input.originY, input.fourth, axis,
        a, b, base.rgb, base.w, coefficient, coverage, mapped);
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1], flags.x != 0,
        input.world.y, coverage, base.rgb, coefficient, base.w);
#ifdef BF_COMPACT_BANDS
    // %287..290 和 RT2.z，颜色与遮罩经过饱和处理，系数固定为 0.5。
    coefficient = 0.5;
#endif
    float3 view = normalize(eye - input.world);
    if (dot(mapped, view) <= 0) {
        mapped = reflect(mapped, view);
    }
    return bfProjectedOutput(mapped, view, base, coefficient, coverage, saturate(a), saturate(b));
}
