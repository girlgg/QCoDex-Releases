struct BfProjectedParameters {
#ifdef BF_COMPACT_ARRAY
    uint4 surface_words[32];
#elif defined(BF_ARRAY_PROJECTED)
    uint4 surface_words[38];
#elif defined(BF_INTACT) && defined(BF_PROJECTED_LAYER)
#ifdef BF_ROTOR
    uint4 surface_words[83];
#else
    uint4 surface_words[80];
#endif
#elif defined(BF_INTACT)
    uint4 surface_words[75];
#elif defined(BF_PROJECTED_LAYER)
    uint4 surface_words[28];
#else
    uint4 surface_words[22];
#endif
    uint4 collection_words[33];
    uint layer_program;
    float overlay_opacity;
    float modulation_weight;
    uint draw_flags;
#ifdef BF_ARRAY_PROJECTED
    float array_threshold;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfProjectedParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(3, 1)]] Texture2D<float4> modulationMap;
[[vk::binding(5, 1)]] Texture2D<float4> thirdMaskMap;
[[vk::binding(7, 1)]] Texture2D<float4> thirdNormalMap;
[[vk::binding(9, 1)]] Texture2D<float4> thirdColorMap;
[[vk::binding(11, 1)]] Texture2D<float4> secondMaskMap;
[[vk::binding(13, 1)]] Texture2D<float4> secondColorMap;
[[vk::binding(15, 1)]] Texture2D<float4> secondNormalMap;
[[vk::binding(17, 1)]] Texture2D<float4> baseColorMap;
[[vk::binding(19, 1)]] Texture2D<float4> baseNormalMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(6, 1)]] SamplerState maskSampler;

// 两种排列的共同运算按 c1a31ef9 的行号取值，保留各自的原生 cb1 以便重准备。
uint4 bfProjectedWords(uint i) {
#ifdef BF_COMPACT_ARRAY
    // 28eb318d。数组从 +160 开始，+276 继续存储常规投影参数。
    if (i >= 10 && i <= 16) {
        return uint4(params.surface_words[i + 7].yzw, params.surface_words[i + 8].x);
    }
    if (i == 17) {
        return uint4(params.surface_words[25].x, params.surface_words[26].zw, params.surface_words[27].x);
    }
    if (i >= 18) {
        return uint4(params.surface_words[i + 9].yzw, params.surface_words[i + 10].x);
    }
#elif defined(BF_ARRAY_PROJECTED)
    // f18766f1。+192 的数组最后一项只用 .x，后续向量从 +308 开始。
    if (i >= 10 && i <= 16) {
        return uint4(params.surface_words[i + 9].yzw, params.surface_words[i + 10].x);
    }
    if (i == 17) {
        return uint4(params.surface_words[27].x, params.surface_words[28].zw, params.surface_words[29].x);
    }
    if (i == 21) {
        return uint4(params.surface_words[32].yzw, params.surface_words[36].w);
    }
    if (i >= 18) {
        return uint4(params.surface_words[i + 11].yzw, params.surface_words[i + 12].x);
    }
#elif defined(BF_INTACT)
#ifdef BF_PROJECTED_LAYER
#ifdef BF_ROTOR
    // 532b5057。三分量字段与尾随标量分别从 +980 和 +1008 开始，模式值在 +1112。
    if (i >= 10 && i <= 16) {
        return uint4(params.surface_words[i + 51].yzw,
            i == 16 ? params.surface_words[69].z : params.surface_words[i + 53].x);
    }
    if (i == 21) {
        return uint4(params.surface_words[73].w, params.surface_words[74].xy, params.surface_words[78].y);
    }
    if (i >= 17) {
        return uint4(params.surface_words[i + 52].w, params.surface_words[i + 53].xyz);
    }
#else
    // 423abb5f。两行曲线使字段平移 32 字节，最后的高度开关再跨过 60 字节。
    if (i >= 10 && i <= 16) {
        return uint4(params.surface_words[i + 49].yzw, params.surface_words[i + 50].x);
    }
    if (i == 21) {
        return uint4(params.surface_words[71].zw, params.surface_words[72].x, params.surface_words[76].x);
    }
    if (i >= 17) {
        return uint4(params.surface_words[i + 50].zw, params.surface_words[i + 51].xy);
    }
#endif
#else
    // 68f6b399 %435..985、%1113..1134、%1318。第 10 行起的字段不再连续。
    if (i >= 10 && i <= 16) {
        return uint4(params.surface_words[i + 47].yzw, params.surface_words[i + 48].x);
    }
    if (i >= 17) {
        return uint4(params.surface_words[i + 48].zw, params.surface_words[i + 49].xy);
    }
#endif
#elif defined(BF_PROJECTED_LAYER)
    if (i == 21) {
        return uint4(params.surface_words[23].xyz, params.surface_words[27].z);
    }
    if (i >= 10) {
        return params.surface_words[i + 2];
    }
#endif
    return params.surface_words[i];
}

float4 bfProjectedRow(uint i) {
    return asfloat(bfProjectedWords(i));
}

#ifdef BF_INTACT
BfGBuffer intactGBuffer(BfProjectedVertex v) {
#else
BfGBuffer projectedGBuffer(BfProjectedVertex v) {
#endif
    // %37..188。世界 XZ 旋转后按两套倍率生成坐标，两路遮罩分别取 s0。
    bool projected = bfProjectedWords(18).x != 0;
    bool second = bfProjectedWords(19).w != 0;
    bool third = bfProjectedWords(18).z != 0;
    float s, c;
    sincos(radians(bfProjectedRow(17).y), s, c);
    float2 plane = float2(c * v.world.x - s * v.world.z, c * v.world.z + s * v.world.x);
    float2 uv = projected ? plane * bfProjectedRow(20).y : v.uv.xy;
    float2 maskUV = projected ? plane * bfProjectedRow(20).x : v.uv.zw;
    float4 color = baseColorMap.SampleBias(surfaceSampler, uv, mipBias);
    float mask = secondMaskMap.SampleBias(maskSampler, maskUV, mipBias).x;
    float4 secondData = secondNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    if (bfProjectedWords(20).w != 0) {
        float curve = bfProjectedCurve(bfProjectedRow(9), 1 - secondData.w);
        mask = saturate(curve + mask - bfProjectedCurve(bfProjectedRow(8), mask) * curve);
    }
    if (second) {
        float4 layer = secondColorMap.SampleBias(surfaceSampler, uv, mipBias);
        if (bfProjectedWords(20).z != 0) {
            layer = saturate(2 * layer - float4(1, 0, 1, 1));
        }
        color = lerp(color, layer, mask);
    }
    uint index = v.selector == 1 ? 1 : v.selector == 2 ? 2 : 0;
    float weight = thirdMaskMap.SampleBias(maskSampler, v.extra.xy, mipBias).x;
    if (third) {
        float4 layer = thirdColorMap.SampleBias(surfaceSampler, v.extra.xy, mipBias);
        float3 factor = bfProjectedWords(19).x != 0 ? bfProjectedRow(14 + index).xyz : 1;
        layer.rgb *= factor * (bfProjectedWords(18).w != 0 ? 2 : 1);
        color = lerp(color, layer, weight);
    }

    // %247..475。法线和遮罩先按第二层权重混合，再应用第三层的导数基。
    float3 tint = bfProjectedWords(13).w != 0 ? bfProjectedRow(min(v.selector, 7u)).xyz : bfProjectedRow(10 + index).xyz;
    float4 data = baseNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    if (second) {
        data = lerp(data, secondData, mask);
    }
    float4 thirdData = thirdNormalMap.SampleBias(surfaceSampler, v.extra.xy, mipBias);
    float3 local = bfProjectedNormal(data.xy);
    float3 n = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 mapped = projected ? float3(c * local.x - s * local.y, 0, -s * local.x - c * local.y) + local.z * n
        : mul(float3x3(v.rowX, v.rowY, v.rowZ), local);
    if (third) {
        mapped = lerp(mapped, bfThirdNormal(v.world, v.extra.xy, n, bfProjectedNormal(thirdData.xy)), weight);
        data.z = lerp(data.z, thirdData.z, weight);
    }
    float alpha = third ? lerp(data.w, thirdData.w, weight) : data.w;
    float tintAmount = bfProjectedWords(19).z != 0 ? alpha : 1;
    if (second && bfProjectedWords(21).y != 0) {
        tintAmount *= mask;
    }
    uint mode = bfProjectedWords(15).w;
    float coverage = mode == 0 ? data.z : mode <= 2 ? bfProjectedRow(16).w : 0;
    if (bfProjectedWords(14).w == 0) {
        tint *= 2 * color.rgb;
    }
    color.rgb = lerp(color.rgb, tint, tintAmount * (1 - coverage));

    // %509..607。覆盖层累加标量，调制层独立控制颜色和标量。
    float4 overlay = overlayMap.SampleBias(surfaceSampler, v.extra.zw, mipBias);
    if (bfProjectedWords(10).w != 0) {
        float amount = overlay.w * bfProjectedRow(11).w;
        color.rgb = lerp(color.rgb, overlay.rgb, amount);
        color.w += amount * bfProjectedRow(12).w;
    }
    float2 modulationUV = projected ? plane * bfProjectedRow(17).w : v.uv.zw;
    float4 modulation = modulationMap.SampleBias(surfaceSampler, modulationUV, mipBias);
    if (bfProjectedWords(17).x != 0) {
        float amount = bfProjectedRow(18).y;
        amount *= second && bfProjectedWords(21).x != 0 ? data.w : 1;
        amount *= third && bfProjectedWords(19).y != 0 ? alpha : 1;
        color.rgb = lerp(color.rgb, 2 * color.rgb * modulation.rgb * bfProjectedRow(13).xyz, amount);
        color.w *= modulation.w * (bfProjectedWords(17).z != 0 ? 2 : 1);
    }

    float a = mode == 1 ? saturate(data.z) : 1;
    float b = mode == 2 ? saturate(data.z) : 1;
#ifdef BF_ARRAY_PROJECTED
    bfApplyProjectedArray(v.uv.xy, v.weight, float3x3(v.rowX, v.rowY, v.rowZ),
#ifdef BF_COMPACT_ARRAY
        asint(params.surface_words[10 + min(v.selector, 7u)].x),
        asfloat(params.surface_words[24].yzw), asfloat(params.surface_words[25].yz),
        asfloat(params.surface_words[26].xy), asfloat(params.surface_words[31].yzwx),
#else
        asint(params.surface_words[12 + min(v.selector, 7u)].x),
        asfloat(params.surface_words[26].yzw), asfloat(params.surface_words[27].yz),
        asfloat(params.surface_words[28].xy), asfloat(params.surface_words[37]),
#endif
        surfaceSampler, color, mapped, coverage, a, b);
#endif
    float3 view = normalize(eye - v.world);
    float facing = dot(mapped, view);
    if (facing <= 0) {
        mapped -= 2 * facing * view;
    }
    float coefficient = 0.5;
#ifdef BF_PROJECTED_LAYER
    bfApplySurfaceLayer(asfloat(params.surface_words[10]), asfloat(params.surface_words[11]),
#ifdef BF_ARRAY_PROJECTED
        asfloat(uint2(params.surface_words[32].w, params.surface_words[33].x)),
        asfloat(uint4(params.surface_words[33].yzw, params.surface_words[34].x)),
        asfloat(uint4(params.surface_words[34].yzw, params.surface_words[35].x)),
        asfloat(uint4(params.surface_words[35].yzw, params.surface_words[36].x)),
        asfloat(params.surface_words[36].yzwx),
#elif defined(BF_ROTOR)
        asfloat(params.surface_words[74].yz), asfloat(uint4(params.surface_words[74].w, params.surface_words[75].xyz)),
        asfloat(uint4(params.surface_words[75].w, params.surface_words[76].xyz)),
        asfloat(uint4(params.surface_words[76].w, params.surface_words[77].xyz)),
        asfloat(uint4(params.surface_words[77].w, params.surface_words[78].xyz)),
#elif defined(BF_INTACT)
        asfloat(params.surface_words[72].xy), asfloat(uint4(params.surface_words[72].zw, params.surface_words[73].xy)),
        asfloat(uint4(params.surface_words[73].zw, params.surface_words[74].xy)),
        asfloat(uint4(params.surface_words[74].zw, params.surface_words[75].xy)),
        asfloat(uint4(params.surface_words[75].zw, params.surface_words[76].xy)),
#else
        asfloat(params.surface_words[23].zw), asfloat(params.surface_words[24]), asfloat(params.surface_words[25]),
        asfloat(params.surface_words[26]), asfloat(params.surface_words[27]),
#endif
        params.collection_words, surfaceSampler,
        v.world, v.world.y - v.originY, v.extra.zw, n, a, b, color.rgb, color.w, coefficient, coverage, mapped);
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1],
        bfProjectedWords(21).w != 0, v.world.y, coverage, color.rgb, coefficient, color.w);
    BfGBuffer result = bfProjectedOutput(mapped, view, color, coefficient, coverage, a, b);
#ifdef BF_LIGHTMAP
    if (v.lightmap.w > 0) {
        float3 flux = bfSingleDirection(v.lightmapUV, v.lightmap, mapped);
        float weight = 0;
#ifdef BF_INTACT
        // b2bc4c18 %1797..1827、%1856..1872。无损实例 +136 为零，两个分支只余选择字控制的 c76.y。
        if (params.surface_words[12 + min(v.selector, 7u)].x != 0) {
            weight = saturate(asfloat(params.surface_words[76].y));
            flux = weight == 1 ? 0 : flux - flux * weight;
        }
#endif
        result.radiance = float4(flux * characterLight.w, weight);
    }
#endif
    return result;
}
