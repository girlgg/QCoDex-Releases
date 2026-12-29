[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;

struct BfDecalParameters {
    uint4 surface_words[5];
    float overlay_opacity;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfDecalParameters> params;

// 4de4262b %23..81、%82..120、%121..165。保留接收面的主轴编码，仅混合 RT0.rgb。
BfDecalOutput normalDecalGBuffer(BfLayeredVertex v) {
    float4 scale = asfloat(params.surface_words[1]);
    uint4 flags = params.surface_words[2];
    uint4 controls = params.surface_words[3];
    float2 uv = (v.uv.xy + scale.xy) * scale.zw;
    float4 packed = normalMap.SampleBias(decalSampler, uv, mipBias);
    float scalar = asfloat(controls.x);
    if (controls.y) {
        scalar *= flags.z ? packed.z : packed.w;
    }
    float3 local = flags.w ? bfProjectedNormal(packed.xy) : float3(0, 0, 1);
    float3 normal = normalize(mul(float3x3(v.rowX, v.rowY, v.rowZ), local));
    float alpha = asfloat(controls.w);
    if (controls.z) {
        alpha *= flags.x ? opacityMap.SampleBias(decalSampler, uv, mipBias).x
                         : flags.z ? packed.w : colorMap.SampleBias(decalSampler, uv, mipBias).w;
        if (flags.y) {
            alpha = bfProjectedCurve(asfloat(params.surface_words[0]), alpha);
        }
    }
    alpha = saturate(alpha);
    uint face;
    float side = bfDecalSide(v.clip.xy, face);
    float2 p = bfDecalProjection(normal, face, side);
    BfDecalOutput result;
    result.primary = float4(p * 0.5 + 0.5, bfDecalScalar(scalar, side), 1) * alpha;
    result.color = result.attributes = float4(0, 0, 0, alpha);
    return result;
}
