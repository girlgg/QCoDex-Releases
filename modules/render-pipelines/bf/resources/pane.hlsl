// 53e5da12 保留 t10 部件号，实例起始即变换地址。另传入放置原点。
struct BfPaneParameters {
#ifdef BF_DAMAGE_LAYER
    uint4 surface_words[11];
#else
    uint4 surface_words[5];
#endif
    uint4 collection_words[33];
    float3 glass_color;
    float opacity_scale;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfPaneParameters> params;
[[vk::binding(2, 1)]] SamplerState paneSampler;
#ifdef BF_DAMAGE_LAYER
[[vk::binding(7, 1)]] Texture2D<float4> damageMap;
[[vk::binding(9, 1)]] Texture2D<float4> paneMap;
[[vk::binding(11, 1)]] Texture2D<float4> grungeMap;
#else
[[vk::binding(1, 1)]] Texture2D<float4> damageMap;
[[vk::binding(3, 1)]] Texture2D<float4> paneMap;
[[vk::binding(5, 1)]] Texture2D<float4> grungeMap;
#endif

BfLayeredVertex rigidPane(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4));
#ifdef BF_DAMAGE_LAYER
    // 898a7140 %2505..2513，t7 的独立 Half2 用于局部高度层。
    v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
#endif
    uint base = bfTransformBase(address, false, 0);
    v.origin = float3(transforms[base + 1].w, transforms[base + 2].w, transforms[base + 3].w);
    return v;
}

// 535b1256 %136..349。距离使用放置原点，视线则使用片元的位置。
#ifdef BF_DAMAGE_ALPHA
float4 paneForward(BfLayeredVertex input, bool front : SV_IsFrontFace) : SV_Target0 {
#else
BfGlassSources paneForward(BfLayeredVertex input, bool front : SV_IsFrontFace) {
#endif
#ifdef BF_DAMAGE_LAYER
    // d5b01900 %142..356。高度曲线占前两行，控制从 +140 开始。
    float4 a = asfloat(params.surface_words[2]);
    float4 b = asfloat(params.surface_words[3]);
    float4 controls = asfloat(uint4(params.surface_words[8].w, params.surface_words[9].xyz));
    uint4 flags = uint4(params.surface_words[9].w, params.surface_words[10].xyz);
    float4 emissionRow = asfloat(params.surface_words[4]);
    bool useHeight = params.surface_words[8].z != 0;
#else
    float4 a = asfloat(params.surface_words[0]);
    float4 b = asfloat(params.surface_words[1]);
    float4 controls = asfloat(params.surface_words[3]);
    uint4 flags = params.surface_words[4];
    float4 emissionRow = asfloat(params.surface_words[2]);
    bool useHeight = params.surface_words[2].w != 0;
#endif
    float4 opacity = asfloat(flags);
    float2 grime = grungeMap.SampleBias(paneSampler, input.uv.zw, mipBias).xy;
    float4 pane = paneMap.SampleBias(paneSampler, input.uv.xy, mipBias);
    float3 damage = damageMap.SampleBias(paneSampler, input.uv.zw, mipBias).xyz;
    float blend = saturate(opacity.w * 0.2 * dot(pane.xy, grime));
    float3 color = lerp(a.rgb, b.rgb, blend);
    float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
    float3 view = normalize(eye - input.world);
    float distanceToOrigin = length(input.origin - eye);
    float grazing = saturate(distanceToOrigin * 0.05) * saturate(1 - abs(dot(axis, view)));
    color = 0.1 + controls.z * (color - 0.1 + grazing * (0.5 - color));
    float scalar = saturate(a.w - blend);
    float2 xy = (input.uv.xy - 0.5) * float2(1, -1);
    float3 local = lerp(float3(0, 0, 1), float3(xy, sqrt(saturate(1 - dot(xy, xy)))),
        (0.5 - saturate(distanceToOrigin * 0.1) * 0.45) * controls.x);
    bool broken = flags.z != 0;
    if (broken) {
        local.xy += (damage.xy * 2 - 1) * pane.w;
    }
    float3x3 frame = float3x3(input.rowX, input.rowY, input.rowZ);
    float3 mapped = mul(frame, local);
    float3 reflected = reflect(-lightDirection, all(mapped == 0) ? 0 : normalize(mapped));
    float cosine = saturate(dot(view, reflected));
    float3 adjust = mul(controls.y * cosine * (view - reflected), frame);
    scalar += exp2(log2(cosine) * 1024) * (min(scalar, controls.w) - scalar) * controls.y;
    float coefficient = 0.5 - blend;
    float metal = controls.z * 0.9;
#ifdef BF_DAMAGE_LAYER
    // %342..356 只对反射调整取反，%617..625 合并后才归一化。
    mapped = mul(frame, local + (front ? adjust : -adjust));
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), float2(b.w, emissionRow.w),
        asfloat(params.surface_words[5]), asfloat(params.surface_words[6]), asfloat(params.surface_words[7]),
        asfloat(params.surface_words[8]), params.collection_words, paneSampler, input.world, input.world.y - input.origin.y,
        input.overlayUV, axis, 1, 1, color, scalar, coefficient, metal, mapped);
    // 43dc54fe %700..705、5d5aaf23 %680..685。先合并表面，再翻转背面。
    if (!front && (params.draw_flags & 4) == 0) {
        mapped = -mapped;
    }
#else
    mapped = mul(frame, (front ? local : -local) + adjust);
#endif
    float3 normal = normalize(mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], useHeight,
        input.world.y, metal, color, coefficient, scalar);
    color = saturate(color);
    float weight = opacity.y + opacity.x * blend + (broken ? damage.z * pane.w : 0);
    float3 emission = color * emissionRow.xyz;
#ifdef BF_DAMAGE_ALPHA
    // 5d5aaf23 %714..771 直接使用 cb4[1].x，独立视图金属倍率为一。
    // %5929..5973 对光照和自发光整体预乘。距离可见度为一。
    float roughness = 1 - scalar;
    normal = normalize(normal);
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, roughness, color), 1);
    }
    float3 lit = bfTransparentLighting(input.world, normal, view, color, color, 1, roughness, dot(normal, view), 1);
    float alpha = saturate(weight);
    return float4((lit + emission) * alpha, alpha);
#else
    return bfGlassOutput(input.world.xyz, normalize(normal), view, color, saturate(coefficient), saturate(metal), scalar, weight, 1, emission);
#endif
}
