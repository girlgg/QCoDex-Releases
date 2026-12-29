struct BfScaledTintParameters {
#ifdef BF_ATLAS
    uint4 surface_words[7];
#else
#if defined(BF_DEBRIS_TINT) || defined(BF_CLUSTER)
    uint4 surface_words[6];
#else
    uint4 surface_words[4];
#endif
#endif
#ifdef BF_SHELL
    uint4 thermal_words[1];
#elif defined(BF_DEBRIS) && !defined(BF_CLUSTER) && !defined(BF_ATLAS)
    uint4 coverage_words[2];
#endif
    float3 tint_color;
    uint draw_flags;
    float normal_scale;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfScaledTintParameters> params;
// 70c47c89 %22..44、%57..122。两路共用 UV 倍率，所选 Alpha 同时参与着色、光滑度及属性。
#ifdef BF_ATLAS
BfGBuffer debrisAtlasGBuffer(BfTintVertex input, bool front : SV_IsFrontFace) {
#elif defined(BF_DEBRIS_TINT)
BfGBuffer debrisTintGBuffer(BfTintVertex input, bool front : SV_IsFrontFace) {
#else
BfGBuffer scaledTintGBuffer(BfTintVertex input) {
#endif
#ifdef BF_CLUSTER
    // f7091bff。c0 供分组顶点定位，其余表面字段整体后移一个寄存器。
    float4 limits = asfloat(params.surface_words[1]);
    float4 tint = asfloat(params.surface_words[2]);
    float4 factors = asfloat(params.surface_words[3]);
    float4 scales = asfloat(params.surface_words[4]);
    bool usePacked = params.surface_words[3].w != 0;
#else
    float4 limits = asfloat(params.surface_words[0]);
    float4 tint = asfloat(params.surface_words[1]);
#ifdef BF_ATLAS
    // 2bf1a23a 直接使用顶点阶段选出的图集 UV。
    float4 factors = float4(1,1,asfloat(params.surface_words[2].w),0);
    float4 scales = asfloat(params.surface_words[5]);
    bool usePacked = params.surface_words[3].w != 0;
#elif defined(BF_DEBRIS_TINT)
    // d02c71e6 %25..48、%92..129。
    float4 factors = float4(asfloat(params.surface_words[4].xy), asfloat(params.surface_words[2].w), 0);
    float4 scales = float4(asfloat(params.surface_words[4].zw), asfloat(params.surface_words[5].x), 0);
    bool usePacked = params.surface_words[3].w != 0;
#else
    float4 factors = asfloat(params.surface_words[2]);
    float4 scales = asfloat(params.surface_words[3]);
    bool usePacked = params.surface_words[2].w != 0;
#endif
#endif
    float2 uv = factors.xy * input.uv;
    float4 base = colorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias);
    float alpha = usePacked ? packed.w : base.w;
    float scalar = saturate(alpha * scales.y);
    float2 xy = ((packed.xy - 0.5) * tint.w + 0.5) * 2 - 1;
    float3 local = float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
    float3 worldNormal = mul(float3x3(input.rowX, input.rowY, input.rowZ), local);
#ifdef BF_DEBRIS_TINT
    // a14efbda %89..99 在归一化之前反转背面法线。d02c71e6 只绘制正面。
    if ((params.draw_flags & 4) == 0 && !front) {
        worldNormal = -worldNormal;
    }
    base.rgb *= input.debrisColor;
#endif
    float3 normal = normalize(worldNormal);
    float3 color = saturate(tint.rgb * base.rgb * (1 + factors.z * (alpha - 1)));
    float attribute = saturate((1 + limits.w * (packed.z - 1)) * scales.z);
    float coefficient = saturate(min(max(limits.x * alpha, limits.y), limits.z) * scales.x);
    return bfPairedMaps(input.world, normal, color, scalar, attribute, coefficient);
}
