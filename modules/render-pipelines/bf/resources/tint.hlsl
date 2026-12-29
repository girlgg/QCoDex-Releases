struct BfTintParameters {
#ifdef BF_PACKED_LAYER
    uint4 surface_words[7];
#elif defined(BF_TINT_LAYER)
    uint4 surface_words[8];
#else
    uint4 surface_words[2];
#endif
    uint4 collection_words[33];
#ifdef BF_PACKED_LAYER
    float layer_strength;
#else
    float3 tint_color;
#endif
    uint draw_flags;
    uint static_surface;
#ifndef BF_PACKED_LAYER
    uint fixed_normal;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfTintParameters> params;
#ifdef BF_FIXED_PACKED_LAYER
[[vk::binding(7, 1)]] Texture2D<float4> colorMap;
[[vk::binding(9, 1)]] Texture2D<float4> normalMap;
#elif defined(BF_PACKED_LAYER)
[[vk::binding(7, 1)]] Texture2D<float4> normalMap;
[[vk::binding(9, 1)]] Texture2D<float4> colorMap;
#else
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
#endif
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

#if defined(BF_TINT_LAYER) && !defined(BF_PACKED_LAYER)
// 46c73cec %14..23、%39..43。相机和投影均使用 b8793385 的偏置采样。
float4 tintMaskDepth(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 10);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    return p.clip;
}

void tintAlphaCoverage(float2 uv : TEXCOORD0) {
    clip(normalMap.SampleBias(surfaceSampler, uv, mipBias).a - 0.5);
}
#endif

// 40871f86 %25..79。Alpha 覆盖由独立深度区段决定。双面法线直接按朝向翻转。
BfGBuffer tintGBuffer(BfTintVertex input, bool front : SV_IsFrontFace) {
    float4 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 base = colorMap.SampleBias(surfaceSampler, input.uv, mipBias);
#ifdef BF_PACKED_LAYER
    // %31..65。t35.z 是基础标量，t35.w 由 cb1 +32 选择。
    float3 color = base.rgb;
    float scalar = packed.z;
#ifdef BF_FIXED_PACKED_LAYER
    float mask = packed.w;
#else
    float mask = params.surface_words[2].x != 0 ? packed.w : 0;
#endif
#else
#ifdef BF_TINT_LAYER
    uint4 tint = params.surface_words[2];
#else
    uint4 tint = params.surface_words[0];
#endif
    uint mode = tint.w;
    float weight = mode == 0 ? 1 : (mode == 1 ? (1 - packed.z) * 2 : 0);
    float3 color = lerp(base.rgb, base.rgb * 2 * asfloat(tint.xyz), weight);
    float scalar = base.a;
    float mask = packed.z;
#endif
    float2 xy = packed.xy * 2 - 1;
    float3 local = float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
    float3 mapped = mul(float3x3(input.rowX, input.rowY, input.rowZ), local);
    float coefficient = 0.5;
#ifdef BF_TINT_LAYER
    // 2ba7bd26 %86..353。两条有效路由的反相遮罩均为零。
    float4 c3 = asfloat(params.surface_words[3]);
    float4 c4 = asfloat(params.surface_words[4]);
    float4 c5 = asfloat(params.surface_words[5]);
    float4 c6 = asfloat(params.surface_words[6]);
    float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
#ifdef BF_FIXED_PACKED_LAYER
    // 9575ac1b %57..65、%320..321、%346..348。无 +32 遮罩开关，后续参数前移一字。
    float4 c2 = asfloat(params.surface_words[2]);
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), c2.xy,
        float4(c2.zw, c3.xy), float4(c3.zw, c4.xy), float4(c4.zw, c5.xy), float4(c5.zw, c6.xy),
        params.collection_words, surfaceSampler, input.world, input.world.y - input.originY,
        input.fourth, axis, 1, 1, color, scalar, coefficient, mask, mapped);
    bool applyHeight = params.surface_words[6].x != 0;
#elif defined(BF_PACKED_LAYER)
    float4 c2 = asfloat(params.surface_words[2]);
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), c2.yz,
        float4(c2.w, c3.xyz), float4(c3.w, c4.xyz), float4(c4.w, c5.xyz), float4(c5.w, c6.xyz),
        params.collection_words, surfaceSampler, input.world, input.world.y - input.originY,
        input.fourth, axis, 1, 1, color, scalar, coefficient, mask, mapped);
    bool applyHeight = params.surface_words[6].y != 0;
#else
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), c3.xy,
        float4(c3.zw, c4.xy), float4(c4.zw, c5.xy), float4(c5.zw, c6.xy), c6.zwxy,
        params.collection_words, surfaceSampler, input.world, input.world.y - input.originY,
        input.fourth, axis, 1, 1, color, scalar, coefficient, mask, mapped);
    bool applyHeight = params.surface_words[7].x != 0;
#endif
#else
    bool applyHeight = params.surface_words[1].y != 0;
#endif
#ifdef BF_FIXED_PACKED_LAYER
    front = true;
#elif !defined(BF_PACKED_LAYER)
    // 3d3aafda 和 f8bd7230 均不读取 SV_IsFrontFace，保持原切线基底方向。
    front = front || params.fixed_normal != 0;
#endif
    float3 normal = normalize(front ? mapped : -mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], applyHeight,
        input.world.y, mask, color, coefficient, scalar);

    float facing = saturate(dot(normalize(normal), normalize(eye - input.world)));
    float exponent = exp2(-1 - (1 - scalar) * (1 - scalar) * 16);
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(saturate(color), saturate(exp2(log2(facing + 1) * exponent)));
    result.attributes = float4(0, saturate(mask), saturate(coefficient), 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
#ifdef BF_LIGHTMAP
    // 004ef736 %440..447、%590..605。选择朝向后再计算方向响应。
    if (input.lightmap.w > 0) {
        result.radiance = float4(bfSingleDirection(input.lightmapUV, input.lightmap, front ? mapped : -mapped) * characterLight.w, 0);
    }
#endif
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, 65280), 255, 0);
    return result;
}
