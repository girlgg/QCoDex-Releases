// cc219301、ad1c74f1 与 c4ed4424。低档没有各向异性系数，标量布局随之改变。
[[vk::binding(0, 1)]] cbuffer BfHair {
#ifdef BF_SIMPLE_HAIR
    uint4 surface_words[4];
    uint lod_word;
#else
    uint4 surface_words[5];
    uint coverage_word;
    uint lod_word;
    uint transparent_edges;
#endif
    float3 base_tint;
    float3 tip_tint;
    float gloss;
    float primary_level;
    float metal;
#ifndef BF_SIMPLE_HAIR
    float anisotropy;
#endif
    uint draw_flags;
};
[[vk::binding(1, 1)]] Texture2D<float4> cardSurface;
[[vk::binding(2, 1)]] SamplerState cardSampler;

struct BfHair {
    float3 normal;
    float3 tangent;
    float3 color;
    float gloss;
    float level;
    float metal;
    float ao;
    float coverage;
};

BfHair bfHairSurface(BfEyeVertex v) {
    float4 texel = cardSurface.SampleBias(cardSampler, v.uv.xy, mipBias);
    float4 a = asfloat(surface_words[0]);
    float4 b = asfloat(surface_words[1]);
    float4 c = asfloat(surface_words[2]);
    float4 d = asfloat(surface_words[3]);
    BfHair o;
    o.normal = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    o.tangent = normalize(float3(v.rowX.y, v.rowY.y, v.rowZ.y));
    o.color = lerp(a.rgb, b.rgb, texel.g);
    o.coverage = texel.a;
#ifdef BF_SIMPLE_HAIR
    bool selectColor = surface_words[3].z != 0 && texel.b >= 1 - d.x;
    o.gloss = saturate(a.w);
    o.level = saturate(b.w);
    o.metal = saturate(c.w);
    o.ao = saturate(1 + d.y * (texel.g - 1));
#else
    bool selectColor = surface_words[3].w != 0 && texel.b >= 1 - d.y;
    o.gloss = saturate(b.w);
    o.level = saturate(c.w);
    o.metal = saturate(d.x);
    o.ao = saturate(1 + d.z * (texel.g - 1));
#endif
    o.color = saturate(asint(lod_word) < 2 && selectColor ? c.rgb : o.color);
    return o;
}

#ifdef BF_SIMPLE_HAIR
BfGBuffer hairSimpleGBuffer(BfEyeVertex v) {
    BfHair a = bfHairSurface(v);
    return bfProjectedOutput(a.normal, normalize(eye - v.world), float4(a.color, a.gloss),
                             a.level, a.metal, a.ao, 1);
}
#else
BfFaceTargets hairGBuffer(BfEyeVertex v) {
    BfHair a = bfHairSurface(v);
    float3 t = normalize(cross(cross(a.normal, a.tangent), a.normal));
    float encoded = saturate(0.5 * asfloat(surface_words[0].w) + 0.5);
    BfFaceTargets result = bfFaceSurface(a.normal, a.gloss, a.color, a.ao, normalize(eye - v.world),
                                          float3(encoded, a.metal, a.level), t, 0, 0, 255);
    result.attributes.a = 245.0 / 255;
    return result;
}

float4 hairForward(BfEyeVertex v) : SV_Target {
    BfHair a = bfHairSurface(v);
    float3 view = normalize(eye - v.world);
    float nv = dot(a.normal, view);
    float rough = 1 - a.gloss;
    float3 f0 = lerp(0.16 * a.level * a.level, a.color, a.metal);
    float opacity = saturate(a.coverage * asfloat(coverage_word));
    if (materialView != 0) {
        return float4(bfTransparentDisplay(a.color, a.normal, rough, f0) * opacity, opacity);
    }
    float encoded = floor(saturate(0.5 * asfloat(surface_words[0].w) + 0.5) * 255 + 0.5) / 255;
    float3 lit = bfFiberLocal(5, v.world - punctualEye, a.normal, a.tangent, view, rough, a.color * (1 - a.metal), f0, encoded);
    float nl = saturate(dot(a.normal, lightDirection));
    if (nl > 0) {
        float alpha = max(rough * rough, 0.002);
        float3 incident = bfForwardVisibility(v.world) * nl * energy;
        float3 diffuse = bfSunDiffuse(a.normal, view, nl, abs(nv), alpha * alpha) * incident;
        float3 spec = bfHairSpecular(bfDiscDirection(view, a.normal), a.normal, a.tangent, view, alpha,
                                      encoded * 2 - 1, f0, incident);
        float fg = preIntegratedFG.SampleLevel(fgSampler, float2(saturate(nv), rough * rough), 0).x;
        lit += (diffuse * (1 - a.metal) * a.color + spec * specularGain * (1 + (rcp(fg) - 1) * f0)) * 0.318309886;
    }
    return float4(lit * opacity, opacity);
}
#endif
