[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;

struct BfDecalParameters {
    uint4 surface_words[6];
    float overlay_opacity;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfDecalParameters> params;

// 7eb3bd44 %12..133。RT0.xy 和 RT2.z 由独立写掩码保留。
BfDecalOutput colorDecalGBuffer(BfLayeredVertex v) {
    float4 c1 = asfloat(params.surface_words[1]);
    float4 c2 = asfloat(params.surface_words[2]);
    uint4 f3 = params.surface_words[3];
    uint4 f4 = params.surface_words[4];
    float2 uv = (v.uv.xy + c2.xy) * c2.zw;
    float4 base = colorMap.SampleBias(decalSampler, uv, mipBias);
    float4 packed = normalMap.SampleBias(decalSampler, uv, mipBias);
    float3 color = c1.rgb;
    if (!f3.z && params.surface_words[5].x) {
        color *= base.rgb;
    }
    bool separate = params.surface_words[1].w != 0;
    float attribute = asfloat(f3.x);
    if (!separate && !f3.z && f4.x) {
        attribute *= packed.z;
    }
    float scalar = asfloat(f3.w);
    if (f4.y) {
        scalar *= f3.z ? packed.z : packed.w;
    }
    float alpha = asfloat(f4.w);
    if (f4.z) {
        alpha *= separate ? opacityMap.SampleBias(decalSampler, uv, mipBias).x : (f3.z ? packed.w : base.w);
        if (f3.y) {
            alpha = bfProjectedCurve(asfloat(params.surface_words[0]), alpha);
        }
    }
    alpha = saturate(alpha);
    uint face;
    float side = bfDecalSide(v.clip.xy, face);
    BfDecalOutput result;
    result.primary = float4(0, 0, bfDecalScalar(scalar, side), 1) * alpha;
    result.color = float4(saturate(color), 1) * alpha;
    result.attributes = float4(0, saturate(attribute), 0, 1) * alpha;
    return result;
}
