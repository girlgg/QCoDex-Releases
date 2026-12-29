BfLayeredVertex staticDetail(BfVertex input) {
#ifdef BF_DETAIL_LAYER
    return bfDetailVertex(input, false, true);
#else
    return bfDetailVertex(input, false, false);
#endif
}

#ifdef BF_DETAIL_LAYER
// 1fb31a1c %26..47 使用第十个流选择部件，第四组 UV 仍取第七个流。
BfLayeredVertex rigidDetail(BfVertex input) {
    return bfDetailVertex(input, true, true);
}
#endif

struct BfDetailParameters {
#ifdef BF_DUAL_UV2
    uint4 surface_words[12];
#elif defined(BF_DUAL_DETAIL) && defined(BF_GROUND_MASK)
    uint4 surface_words[17];
#elif defined(BF_DUAL_DETAIL) && defined(BF_GROUND_DETAIL)
    uint4 surface_words[18];
#elif defined(BF_DUAL_DETAIL)
    uint4 surface_words[15];
#elif (defined(BF_GROUND_UV2) || defined(BF_GROUND_MASKED_DETAIL)) && defined(BF_COLOUR_UV2)
    uint4 surface_words[10];
#elif defined(BF_GROUND_MASKED_DETAIL) || defined(BF_GROUND_UV2)
    uint4 surface_words[8];
#elif defined(BF_GROUND_LOCAL_MASK)
    uint4 surface_words[13];
#elif defined(BF_GROUND_LOCAL)
    uint4 surface_words[14];
#elif defined(BF_GROUND_DETAIL)
    uint4 surface_words[16];
#elif defined(BF_COLOUR_UV2)
    uint4 surface_words[9];
#elif defined(BF_COLOUR_DETAIL)
    uint4 surface_words[15];
#elif defined(BF_DETAIL_LAYER)
    uint4 surface_words[13];
#else
    uint4 surface_words[7];
#endif
    uint4 collection_words[33];
    uint layer_program;
#ifdef BF_DUAL_DETAIL
    float second_color_weight;
    float second_normal_weight;
    float second_scalar_weight;
    float second_channel_weight;
    float first_color_weight;
    float first_normal_weight;
    float first_scalar_weight;
    float first_channel_weight;
#else
    float detail_color_weight;
    float detail_normal_weight;
#endif
    uint draw_flags;
#ifdef BF_COLOUR_ATLAS
    float4 colour_page;
    float4 colour_border;
#endif
#ifdef BF_GROUND_DETAIL
    float4 ground_page;
#endif
#ifdef BF_COLOUR_ATLAS
    float terrain_color_weight;
#endif
#ifdef BF_GROUND_MASK
    uint mask_primary_uv;
    uint use_ground_normal;
#elif defined(BF_GROUND_DETAIL)
    float ground_distance_up;
    float ground_distance_side;
    uint use_ground_normal;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfDetailParameters> params;
#ifndef BF_DUAL_DETAIL
[[vk::binding(1, 1)]] Texture2D<float4> detailNormalMap;
[[vk::binding(3, 1)]] Texture2D<float4> detailColorMap;
#endif
#ifdef BF_DETAIL_LAYER
static const uint detailOffset = 2;
#else
static const uint detailOffset = 0;
#ifndef BF_DUAL_UV2
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;
[[vk::binding(7, 1)]] Texture2D<float4> colorMap;
#endif
#endif
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

// fd5d1ce5 比 51cf66c9 少开头两行曲线，之后的双细节字段同序。
#ifdef BF_DUAL_UV2
static const uint dualOffset = 2;
#else
static const uint dualOffset = 0;
#endif

#ifdef BF_COLOUR_DETAIL
// cdf9d0fc %178..321。诊断开关独立于颜色混合模式。页表使用点采样和向零取整。
float3 bfTerrainColour(float3 color, float3 world, float3 axis) {
#ifdef BF_DUAL_DETAIL
    // 51cf66c9 的颜色页参数从 cb1+156 开始，地表融合字段随后从 +196 开始。
    uint4 colourWords = uint4(params.surface_words[9 - dualOffset].w, params.surface_words[10 - dualOffset].xyz);
    float4 ramp = asfloat(uint4(params.surface_words[10 - dualOffset].w, params.surface_words[11 - dualOffset].xyz));
    float upper = asfloat(params.surface_words[11 - dualOffset].w);
#elif defined(BF_COLOUR_UV2)
    // 91d5f4f5 %173..313。两组坐标的排列将颜色参数前移两个寄存器。
    uint4 colourWords = params.surface_words[6];
    float4 ramp = asfloat(params.surface_words[7]);
    float upper = asfloat(params.surface_words[8].x);
#else
    uint4 colourWords = params.surface_words[8];
    float4 ramp = asfloat(params.surface_words[9]);
    float upper = asfloat(params.surface_words[10].x);
#endif
    float4 gains = asfloat(colourWords);
    float brightness = dot(color, float3(0.2126, 0.7152, 0.0722));
    float luminanceWeight = gains.y * saturate((brightness - ramp.w) / (upper - ramp.w));
    float slopeWeight = gains.x * saturate((axis.y - ramp.y) / (ramp.z - ramp.y));
    float amount = saturate(luminanceWeight + slopeWeight);
    uint diagnostic = colourWords.w;
    if (diagnostic != 0) {
        return diagnostic == 1 ? amount : diagnostic == 2 ? luminanceWeight : diagnostic == 3 ? slopeWeight : 0;
    }
    uint mode = colourWords.z;
#ifdef BF_COLOUR_ATLAS
    float4 tile = params.colour_page;
    float4 border = params.colour_border;
    float2 p = world.xz * tile.w + 0.5;
    int2 cell = int2(trunc(p * tile.z)) & (int(tile.z) - 1);
    float3 entry = colourIndirection.Load(int3(cell, 0)).rgb * 255;
    float scale = float(1u << (uint(entry.z) & 31u));
    float2 uv = border.xy + round(entry.xy) * border.zw + frac(p * scale) * tile.xy;
    float3 sampleColor = terrainColourMap.SampleLevel(terrainColourSampler, uv, 0).rgb;
    return mode == 1 ? lerp(color, bfDetailOverlay(color, sampleColor), amount)
                     : lerp(color, 2 * color * sampleColor, ramp.x);
#else
    return mode == 0 || mode == 2 ? color : 0;
#endif
}

uint4 bfDetailRow(uint i) {
#ifdef BF_COLOUR_UV2
#ifdef BF_DUAL_UV2
    return params.surface_words[10];
#else
    return uint4(params.surface_words[8].yzw, 0);
#endif
#elif defined(BF_GROUND_DETAIL)
#if defined(BF_DUAL_DETAIL) && defined(BF_GROUND_MASK)
    // 566736aa。+196 选择遮罩 UV，+200 控制高度，+204 控制地表法线。
    if (i == 8) {
        return uint4(params.surface_words[12].xz, params.surface_words[13].xy);
    }
    if (i == 12) {
        return uint4(params.surface_words[16].zw, 0, 0);
    }
    return uint4(params.surface_words[i + 4].zw, params.surface_words[i + 5].xy);
#elif defined(BF_DUAL_DETAIL)
    if (i == 8) {
        return uint4(params.surface_words[12].xw, params.surface_words[13].yz);
    }
    return uint4(params.surface_words[i + 4].yzw, params.surface_words[i + 5].x);
#elif defined(BF_GROUND_MASK)
    if (i == 8) {
        return uint4(params.surface_words[10].yw, params.surface_words[11].yz);
    }
    return uint4(params.surface_words[i + 2].w, params.surface_words[i + 3].xyz);
#else
    if (i == 8) {
        return uint4(params.surface_words[10].y, params.surface_words[11].xzw);
    }
    return params.surface_words[i + 3];
#endif
#else
    // +128..163 插入颜色调节参数，后续字段整体偏移九个字。
    return uint4(params.surface_words[i + 2].yzw, params.surface_words[min(i + 3, 14u)].x);
#endif
}
#elif defined(BF_GROUND_LOCAL_MASK)
// af47fe14 %383..625。省去颜色页，局部层起点为 +144。最后一行只读取两个标量。
uint4 bfDetailRow(uint i) {
    if (i == 8) {
        return uint4(params.surface_words[8].xz, params.surface_words[9].xy);
    }
    if (i == 12) {
        return uint4(params.surface_words[12].zw, 0, 0);
    }
    return uint4(params.surface_words[i].zw, params.surface_words[i + 1].xy);
}
#elif defined(BF_DUAL_DETAIL)
// %460..754。局部层从 cb1+164 开始，最后只读到 +224。
uint4 bfDetailRow(uint i) {
    if (i == 8) {
        return uint4(params.surface_words[9].w, params.surface_words[10].xyz);
    }
    return uint4(params.surface_words[i + 1].w, params.surface_words[i + 2].xyz);
}
#elif defined(BF_GROUND_LOCAL)
uint4 bfDetailRow(uint i) {
    if (i == 8) {
        return uint4(params.surface_words[8].xw, params.surface_words[9].yz);
    }
    return uint4(params.surface_words[i].w, params.surface_words[i + 1].xyz);
}
#else
uint4 bfDetailRow(uint i) {
    return params.surface_words[i];
}
#endif

BfGBuffer detailGBuffer(BfLayeredVertex v) {
#ifdef BF_DUAL_DETAIL
    float4 layerUV = asfloat(params.surface_words[4 - dualOffset]);
    float3x3 object = (float3x3)bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    float scale = params.surface_words[9 - dualOffset].z == 0 ? 1 : length(float3(object[0].x, object[1].x, object[2].x));
    float2 uv = v.uv.xy * layerUV.xy;
    float2 detailUV = v.uv.zw * scale * layerUV.zw;
    float4 base = colorMap.SampleBias(surfaceSampler, uv, mipBias);
    float3 color = bfDetailOverlay(base.rgb, asfloat(params.surface_words[2 - dualOffset].xyz));
    float4 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias);
    float2 range = asfloat(params.surface_words[5 - dualOffset].zw);
    float m = saturate((packed.w - range.x) / (range.y - range.x));
    bool objectSpace = params.surface_words[6 - dualOffset].x != 0;
    float2 channels = objectSpace ? float2(m, 1) : float2(packed.z, m);

    // %154..206。第一条曲线围绕阈值折返，第二条曲线的上下界按原程序逆序。
    uint route = params.surface_words[9 - dualOffset].y;
    float blend = route == 0 ? color.r : route == 1 ? color.g : route == 2 ? color.b : route == 3 ? channels.x : 0;
    if (params.surface_words[8 - dualOffset].z == 0) {
        float pivot = asfloat(params.surface_words[3 - dualOffset].x);
        float width = 0.5 * asfloat(params.surface_words[9 - dualOffset].x);
        float lo = saturate(pivot - width), hi = saturate(pivot + width);
        float ramp = bfLayerRamp((blend - lo) / (hi - lo));
        float folded = saturate(ramp <= pivot ? 1 - ramp : ramp);
        float end = (1 - asfloat(params.surface_words[8 - dualOffset].y)) * 0.5;
        float start = 1 - end;
        blend = bfLayerRamp((folded - start) / (end - start));
        if (params.surface_words[8 - dualOffset].w != 0) {
            blend = 1 - blend;
        }
    }

    // %207..459。颜色与法线使用同一遮罩，先混合两端权重，再调制各自通道。
    float4 first = asfloat(uint4(params.surface_words[7 - dualOffset].yzw, params.surface_words[8 - dualOffset].x));
    float4 second = asfloat(uint4(params.surface_words[6 - dualOffset].yzw, params.surface_words[7 - dualOffset].x));
    float4 weights = lerp(first, second, blend);
    float4 layer = lerp(firstColorMap.SampleBias(surfaceSampler, detailUV, mipBias),
        secondColorMap.SampleBias(surfaceSampler, detailUV, mipBias), blend);
    float4 micro = lerp(firstNormalMap.SampleBias(surfaceSampler, detailUV, mipBias),
        secondNormalMap.SampleBias(surfaceSampler, detailUV, mipBias), blend);
    color = lerp(color, bfDetailOverlay(color, layer.rgb), weights.x);
    float scalar = lerp(base.w, base.w * 2 * layer.w, weights.z);
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 local = objectSpace ? mul(mul(object, packed.xyz * 2 - 1), basis) : bfProjectedNormal(packed.xy);
    float3 normal = bfThirdNormal(v.world, detailUV, mul(basis, local),
        bfProjectedNormal((micro.xy - 0.5) * weights.y + 0.5));
    channels = lerp(channels, channels * micro.zw, weights.w);
#else
    // b4a4f915 %31..191。两次逐色叠加与独立的标量曲线。
    float4 uvScale = asfloat(params.surface_words[2 + detailOffset]);
    float4 weights = asfloat(params.surface_words[4 + detailOffset]);
    float4 detail = asfloat(params.surface_words[5 + detailOffset]);
    float3x3 object = (float3x3)bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    float scale = params.surface_words[5 + detailOffset].w == 0 ? 1 : length(float3(object[0].x, object[1].x, object[2].x));
    float2 uv = v.uv.xy * uvScale.xy;
    float2 detailUV = v.uv.zw * scale * uvScale.zw;
    float4 base = colorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 layer = detailColorMap.SampleBias(surfaceSampler, detailUV, mipBias);
    float3 color = bfDetailOverlay(base.rgb, asfloat(params.surface_words[1 + detailOffset].xyz));
    color = lerp(color, bfDetailOverlay(color, layer.rgb), weights.z);
    float scalar = params.surface_words[5 + detailOffset].z != 0 ? bfProjectedCurve(asfloat(params.surface_words[0]), base.w) : base.w;
    scalar = lerp(scalar, scalar * 2 * layer.w, weights.w);

    // %192..367。物体空间排列先转入切线基，再应用第二组 UV 导数。
    float4 micro = detailNormalMap.SampleBias(surfaceSampler, detailUV, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias);
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    bool objectSpace = params.surface_words[4 + detailOffset].y != 0;
    float3 local = objectSpace ? mul(mul(object, packed.xyz * 2 - 1), basis) : bfProjectedNormal(packed.xy);
    float3 normal = bfThirdNormal(v.world, detailUV, mul(basis, local),
        bfProjectedNormal((micro.xy - 0.5) * detail.x + 0.5));
    float lower = asfloat(params.surface_words[3 + detailOffset].w);
    float m = saturate((packed.w - lower) / (weights.x - lower));
    float2 channels = objectSpace ? float2(m, 1) : float2(packed.z, m);
    channels = lerp(channels, channels * micro.zw, detail.y);
#endif
#ifdef BF_COLOUR_UV2
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    color = bfTerrainColour(color, v.world, axis);
#elif defined(BF_GROUND_MASKED_DETAIL)
    // 1e2d57a9 %797..804、%879..880。未经附加层，直接以 t35.r 混合地表。
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
#elif defined(BF_DETAIL_LAYER)
    // 81e6e192 %374..643。局部层使用未饱和的第一路遮罩，另两路表面输出不受混合影响。
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
#ifdef BF_COLOUR_DETAIL
    color = bfTerrainColour(color, v.world, axis);
#endif
    float layerCoefficient = 0.5, layerMask = 0;
#ifdef BF_DUAL_DETAIL
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]),
#else
    bfApplySurfaceLayer(asfloat(params.surface_words[1]), asfloat(params.surface_words[2]),
#endif
        asfloat(bfDetailRow(8).zw), asfloat(bfDetailRow(9)), asfloat(bfDetailRow(10)),
        asfloat(bfDetailRow(11)), asfloat(bfDetailRow(12)), params.collection_words,
        surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis, channels.x, 0,
        color, scalar, layerCoefficient, layerMask, normal);
#endif
    float coefficient = 0.5;
#ifdef BF_GROUND_DETAIL
#ifdef BF_DUAL_DETAIL
    if (params.surface_words[5 - dualOffset].y == 0) {
#else
    if (params.surface_words[3 + detailOffset].z == 0) {
#endif
        channels.y = 1;
    }
#ifdef BF_GROUND_MASK
    float2 distances = 0;
#ifdef BF_DUAL_DETAIL
    // %1297..1304，t37.R。
    bool useDetail = params.surface_words[12].w == 0;
    float2 maskUV = params.surface_words[12].y != 0 ? v.uv.xy : v.uv.zw;
#elif defined(BF_GROUND_MASKED_DETAIL) && defined(BF_COLOUR_UV2)
    bool useDetail = params.surface_words[9].x == 0;
    float2 maskUV = params.surface_words[8].z != 0 ? v.uv.xy : v.uv.zw;
#elif defined(BF_GROUND_MASKED_DETAIL)
    bool useDetail = params.surface_words[6].w == 0;
    float2 maskUV = params.surface_words[6].y != 0 ? v.uv.xy : v.uv.zw;
#elif defined(BF_GROUND_LOCAL_MASK)
    bool useDetail = params.surface_words[8].w == 0;
    float2 maskUV = params.surface_words[8].y != 0 ? v.uv.xy : v.uv.zw;
#else
    bool useDetail = params.surface_words[11].x == 0;
    float2 maskUV = params.surface_words[10].z != 0 ? v.uv.xy : v.uv.zw;
#endif
    float groundAmount = groundMask.SampleBias(surfaceSampler, maskUV, mipBias).x;
#elif defined(BF_GROUND_UV2)
    // b254fc18 %823..933 与 c90e8970 %968..1075 分开读取高度页和合成页。
    float3 axisUV2 = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
#ifdef BF_DUAL_UV2
    float2 distances = asfloat(params.surface_words[10].yz);
    bool useDetail = params.surface_words[11].x == 0;
#elif defined(BF_COLOUR_UV2)
    float2 distances = asfloat(params.surface_words[8].zw);
    bool useDetail = params.surface_words[9].y == 0;
#else
    float2 distances = asfloat(params.surface_words[6].yz);
    bool useDetail = params.surface_words[7].x == 0;
#endif
    float groundAmount = 0;
#elif defined(BF_DUAL_DETAIL)
    float2 distances = asfloat(params.surface_words[12].yz);
    bool useDetail = params.surface_words[13].x == 0;
    float groundAmount = 0;
#elif defined(BF_GROUND_LOCAL)
    float2 distances = asfloat(params.surface_words[8].yz);
    bool useDetail = params.surface_words[9].x == 0;
    float groundAmount = 0;
#else
    float2 distances = asfloat(params.surface_words[10].zw);
    bool useDetail = params.surface_words[11].y == 0;
    float groundAmount = 0;
#endif
#ifdef BF_GROUND_UV2
    float3x4 groundTransform = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    bfMixGround(params.ground_page, distances, useDetail, v.world, axisUV2, groundAmount,
        bfTransform(groundTransform, v.localPosition).xz, color, scalar, normal, channels);
#else
    bfMixGround(params.ground_page, distances, useDetail, v.world, axis, groundAmount,
        color, scalar, normal, channels);
#endif
    float3 unusedColor = 0;
#ifdef BF_DUAL_UV2
    bool heightEnabled = params.surface_words[10].w != 0;
#elif defined(BF_GROUND_UV2) && defined(BF_COLOUR_UV2)
    bool heightEnabled = params.surface_words[9].x != 0;
#elif defined(BF_GROUND_UV2)
    bool heightEnabled = params.surface_words[6].w != 0;
#elif defined(BF_GROUND_MASKED_DETAIL) && defined(BF_COLOUR_UV2)
    bool heightEnabled = params.surface_words[8].w != 0;
#elif defined(BF_GROUND_MASKED_DETAIL)
    bool heightEnabled = params.surface_words[6].z != 0;
#else
    bool heightEnabled = bfDetailRow(8).y != 0;
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1],
        heightEnabled, v.world.y, 0, unusedColor, coefficient, scalar);
#else
    bfHeightFactors(params.collection_words[0], params.collection_words[1],
        bfDetailRow(6 + detailOffset).y != 0, v.world.y, 0, color, coefficient, scalar);
#endif
    channels = saturate(channels);
    float3 view = normalize(eye - v.world);
    float facing = dot(normal, view);
    if (facing <= 0) {
        normal -= 2 * facing * view;
    }
#ifdef BF_LIGHTMAP
    // b34d88b7 %1050..1083、a4faf06d %2048..2096。地表混合与朝向修正之后取方向响应。
    float3 receiverNormal = normal;
#endif
    normal = normalize(normal);
    uint mode = bfDetailRow(6 + detailOffset).x;
#ifdef BF_DUAL_DETAIL
    color = mode == 0 ? saturate(color) : mode == 2 ? blend : 0;
#else
    color = mode == 0 ? saturate(color) : mode == 2 ? 1 : 0;
#endif
    float a = channels.x;
#ifdef BF_GROUND_DETAIL
    float b = channels.y;
#elif defined(BF_DUAL_DETAIL)
    float b = params.surface_words[5].y != 0 ? channels.y : 1;
#else
    float b = params.surface_words[3 + detailOffset].z != 0 ? channels.y : 1;
#endif
    float exponent = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    float cosine = saturate(dot(normalize(normal), view));
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(color, saturate(a - 1 + exp2(log2(cosine + a) * exponent)));
    result.attributes = float4(0, 0, saturate(coefficient), 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
#ifdef BF_LIGHTMAP
    if (v.lightmap.w > 0) {
        result.radiance = float4(bfSingleDirection(v.lightmapUV, v.lightmap, receiverNormal) * characterLight.w, 0);
    }
#endif
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, uint(a * 255 + 0.5) << 8), uint(b * 255 + 0.5), 0);
    return result;
}
