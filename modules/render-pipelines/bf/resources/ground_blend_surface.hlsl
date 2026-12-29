struct BfGroundBlendParameters {
#ifdef BF_GROUND_BLEND_UV2
    uint4 surface_words[24];
#elif defined(BF_GROUND_DETAIL)
    uint4 surface_words[30];
#else
    uint4 surface_words[29];
#endif
    uint4 collection_words[33];
    uint layer_program;
    uint draw_flags;
#ifdef BF_GROUND_DETAIL
    float4 ground_page;
    float ground_distance_up;
    float ground_distance_side;
    uint use_ground_normal;
#else
    float3 overlay_color;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfGroundBlendParameters> params;

#ifdef BF_GROUND_BLEND_UV2
BfLayeredVertex staticGroundBlendUV2(BfVertex input) {
    return bfDetailVertex(input, false, false);
}
#else
// 298d671b：未破坏路径只需当前变换、第一、第二、第四组 UV 与切线坐标系。
BfLayeredVertex staticGroundBlend(BfVertex input) {
    return bfDetailVertex(input, false, true);
}

#endif

// %406..436、%456..482。每层独立与第一层比较，然后依次混合。
float bfGroundBlendWeight(float mask, float first, float other, bool inverse) {
    float h = lerp(first, min(first, other), mask);
    float bias = inverse ? 1 - h : saturate(2 * (h - 0.5));
    float x = saturate(mask + saturate((mask - 0.05) * (inverse ? 20 : 4)) * bias);
    return x < 0.5 ? 2 * x * x : 1 - 2 * (1 - x) * (1 - x);
}

#ifdef BF_GROUND_BLEND_UV2
BfGBuffer groundBlendUV2GBuffer(BfLayeredVertex v) {
    // f01f741a 省去附加层，缩放和地表距离跨两个寄存器。
    uint4 mode = uint4(params.surface_words[21].zw, params.surface_words[22].xy);
    uint4 ground = uint4(params.surface_words[22].zw, params.surface_words[23].xy);
    float4 scales = asfloat(uint4(params.surface_words[16].yz, params.surface_words[17].xy));
    uint route = params.surface_words[16].x;
    bool objectNormal = params.surface_words[18].z != 0;
    float3 tint = asfloat(params.surface_words[15].yzw);
#else
BfGBuffer groundBlendGBuffer(BfLayeredVertex v) {
    uint4 mode = params.surface_words[24];
#ifdef BF_GROUND_DETAIL
    uint4 ground = params.surface_words[25];
#endif
    float4 scales = asfloat(params.surface_words[19]);
    uint route = params.surface_words[18].w;
    bool objectNormal = params.surface_words[21].x != 0;
    float3 tint = asfloat(params.surface_words[18].xyz);
#endif
    float2 blendUV = route == 0 ? v.uv.xy : route == 1 ? v.uv.zw : 0;
    float2 uv = v.uv.zw * scales.zw;
    float3 mask = blendMap.SampleBias(surfaceSampler, blendUV * scales.xy, mipBias).rgb;
    float4 base = baseColorMap.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float4 packed = baseNormalMap.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float4 second = secondColorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 secondData = secondNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 third = thirdColorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 thirdData = thirdNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    float first = objectNormal ? packed.w : packed.z;
    float w = bfGroundBlendWeight(mask.x, first, secondData.z, mode.y == 0);
    float z = bfGroundBlendWeight(mask.y, first, thirdData.z, mode.y == 0);
    float4 combined = lerp(lerp(base, second, w), third, z);
    float3 color = lerp(combined.rgb, bfDetailOverlay(combined.rgb, tint), mask.z);
    float scalar = combined.a;
    float2 channels = float2(lerp(lerp(first, secondData.z, mask.x), thirdData.z, mask.y),
        lerp(lerp(objectNormal ? 1 : packed.w, secondData.w, w), thirdData.w, z));

    // %646..817。物体空间法线先按放置轴变换，再投影回插值切线基底。
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 local = bfProjectedNormal(packed.xy);
    if (objectNormal) {
        uint address = bfInstanceAddress(v.instanceIndex);
        float3x3 rows = (float3x3)bfObject(bfTransformBase(address, false, 0));
        local = mul(mul(rows, packed.xyz * 2 - 1), basis);
    }
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float2 pair = lerp(0.5, secondData.xy, w);
    pair = lerp(pair, 2 * pair * thirdData.xy, z);
    float3 normal = lerp(mul(basis, local), bfThirdNormal(v.world, v.uv.zw, axis, bfProjectedNormal(pair)), saturate(w + z));

    // %891..1152。仅第一路遮罩参与曲线，附件保留附加层之前的两路值。
    float coefficient = 0.5;
    float unusedMask = 0;
#ifdef BF_GROUND_DETAIL
#ifndef BF_GROUND_BLEND_UV2
    float4 a = asfloat(params.surface_words[26]);
    float4 b = asfloat(params.surface_words[27]);
    float4 c = asfloat(params.surface_words[28]);
    float4 d = asfloat(params.surface_words[29]);
    bfApplySurfaceLayer(asfloat(params.surface_words[16]), asfloat(params.surface_words[17]),
        float2(asfloat(ground.w), a.x), float4(a.yzw,b.x), float4(b.yzw,c.x), float4(c.yzw,d.x), d.yzwx,
        params.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis, channels.x, 0,
        color, scalar, coefficient, unusedMask, normal);

#endif
    bfMixGround(params.ground_page, asfloat(uint2(mode.w,ground.x)), ground.z == 0,
        v.world, axis, 0,
#ifdef BF_GROUND_BLEND_UV2
        bfTransform(bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0)), v.localPosition).xz,
#endif
        color, scalar, normal, channels);
    float3 unusedColor = 0;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], ground.y != 0, v.world.y, 0,
        unusedColor, coefficient, scalar);
#else
    // 752ed032 %879..1210。无地表页和距离项，世界高度直接调制三层颜色。
    float4 a = asfloat(params.surface_words[25]);
    float4 b = asfloat(params.surface_words[26]);
    float4 c = asfloat(params.surface_words[27]);
    float4 d = asfloat(params.surface_words[28]);
    bfApplySurfaceLayer(asfloat(params.surface_words[16]), asfloat(params.surface_words[17]),
        a.xy, float4(a.zw, b.xy), float4(b.zw, c.xy), float4(c.zw, d.xy), d.zwxy,
        params.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis, channels.x, 0,
        color, scalar, coefficient, unusedMask, normal);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], mode.w != 0, v.world.y, 0,
        color, coefficient, scalar);
#endif
    float3 view = normalize(eye - v.world);
    float facing = dot(normal, view);
    if (facing <= 0) {
        normal -= 2 * facing * view;
    }
    color = mode.z == 0 ? color : mode.z == 1 ? float3(w, z, mask.z) : 0;
    channels = saturate(channels);
    return bfProjectedOutput(normal, view, float4(color, scalar), coefficient, 0, channels.x, channels.y);
}
