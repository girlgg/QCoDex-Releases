struct BfMaskedBlendParams {
#ifdef BF_COMPACT_BLEND
    uint4 surface_words[3];
#else
    uint4 surface_words[9];
#endif
    uint4 collection_words[33];
    uint layer_program;
    float detail_weight;
    float modulation_weight;
    float base_scale;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfMaskedBlendParams> params;

BfLayeredVertex staticDetail(BfVertex input) {
#ifdef BF_COMPACT_BLEND
    return bfDetailVertex(input, false, false);
#else
    return bfDetailVertex(input, false, true);
#endif
}

#ifdef BF_COMPACT_BLEND
BfLayeredVertex rigidDetail(BfVertex input) {
    return bfDetailVertex(input, true, false);
}
#endif

BfGBuffer maskedBlendGBuffer(BfLayeredVertex v) {
    // %40..164。颜色与属性共用遮罩，标量额外按调制图的 alpha 做两次混合。
#ifdef BF_COMPACT_BLEND
    // 74320f3e %34..253。没有附加表面层，+4 为高度开关，+36 为基础缩放。
    uint4 detail = uint4(params.surface_words[0].yzw, params.surface_words[1].x);
    uint4 mode = uint4(params.surface_words[1].yzw, params.surface_words[2].x);
    float2 uv = v.uv.xy * asfloat(params.surface_words[2].y);
#else
    uint4 detail = params.surface_words[6];
    uint4 mode = params.surface_words[7];
    float2 uv = v.uv.xy * asfloat(params.surface_words[8].x);
#endif
    float4 base = firstColor.SampleBias(surfaceSampler, uv, mipBias);
    float4 packed = firstNormal.SampleBias(surfaceSampler, uv, mipBias);
    if (mode.w != 0) {
        float mask = blendMask.SampleBias(surfaceSampler, v.uv.zw, mipBias).r;
        base = lerp(base, secondColor.SampleBias(surfaceSampler, v.uv.xy, mipBias), mask);
        packed = lerp(packed, secondNormal.SampleBias(surfaceSampler, v.uv.xy, mipBias), mask);
    }
    if (mode.y != 0) {
        float4 layer = modulationMap.SampleBias(surfaceSampler, v.uv.zw, mipBias);
        float weight = asfloat(mode.z);
        base.rgb = lerp(base.rgb, 2 * base.rgb * layer.rgb, weight);
        float value = bfDetailOverlay(base.www, layer.www).x;
        float width = asfloat(mode.x);
        float ramp = smoothstep(0, 1, (layer.w - 1 + width) / width);
        base.w = lerp(lerp(base.w, value, weight), layer.w, saturate(ramp * weight));
    }

    // %165..258。Z 来自原始法线，细节只改变 XY。
    float3 local = bfProjectedNormal(packed.xy);
    float2 channels = packed.zw;
    if (detail.z != 0) {
        float3x3 object = (float3x3)bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
        float scale = length(float3(object[0].x, object[1].x, object[2].x));
        float4 sampleValue = detailMap.SampleBias(surfaceSampler, v.uv.xy * asfloat(detail.w) * scale, mipBias);
        local.xy += (sampleValue.xy * 2 - 1) * asfloat(detail.y);
        channels *= 1 + (sampleValue.zw - 1) * asfloat(detail.y);
    }
    float3 normal = mul(float3x3(v.rowX, v.rowY, v.rowZ), local);
    float coefficient = 0.5;
#ifndef BF_COMPACT_BLEND
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float4 a = asfloat(params.surface_words[2]), b = asfloat(params.surface_words[3]);
    float4 c = asfloat(params.surface_words[4]), d = asfloat(params.surface_words[5]);
    float coverage = 0;
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]),
        a.xy, float4(a.zw,b.xy), float4(b.zw,c.xy), float4(c.zw,d.xy), d.zwxy,
        params.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis,
        channels.x, channels.y, base.rgb, base.w, coefficient, coverage, normal);
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1], detail.x != 0, v.world.y, 0,
        base.rgb, coefficient, base.w);
    BfGBuffer result = bfProjectedOutput(normal, normalize(eye - v.world), base, coefficient, 0, saturate(channels.x), saturate(channels.y));
#ifdef BF_LIGHTMAP
    if (v.lightmap.w > 0) {
        result.radiance = float4(bfSingleDirection(v.lightmapUV, v.lightmap, normal) * characterLight.w, 0);
    }
#endif
    return result;
}
