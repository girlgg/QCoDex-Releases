// 52ec97ad %37..126。距离以放置原点计算，视线以像素世界坐标计算。
BfGBuffer glazedGBuffer(BfLayeredVertex v, bool front : SV_IsFrontFace) {
    float4 primary = primaryMask.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float2 secondary = secondaryMask.SampleBias(surfaceSampler, v.uv.zw, mipBias).xy;
    float weight = saturate(0.2 * glaze.mask_scale * dot(primary.xy, secondary));
#ifdef BF_RIGID_GLAZED
    const uint first = 0;
    float4 control = asfloat(uint4(glaze.surface_words[3].yzw, glaze.surface_words[4].x));
    bool useDetail = glaze.surface_words[4].x != 0;
    bool heightEnabled = glaze.surface_words[2].w != 0;
#else
    const uint first = 2;
    float4 control = asfloat(glaze.surface_words[9]);
    bool useDetail = glaze.surface_words[9].w != 0;
    bool heightEnabled = glaze.surface_words[8].z != 0;
#endif
    float4 base = asfloat(glaze.surface_words[first]);
    float3 color = lerp(base.rgb, asfloat(glaze.surface_words[first + 1].xyz), weight);
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 view = normalize(eye - v.world);
    float range = length(v.origin - eye);
    float grazing = saturate(range * 0.05) * saturate(1 - abs(dot(view, axis)));
    color = 0.1 + (color - 0.1 + grazing * (0.5 - color)) * control.y;
    float scalar = saturate(base.w - weight);

    // %131..258。径向扰动先送世界空间反射，再把修正向量投回局部基。
    // 52ec97ad %131..141 与 29db79d5 %125..135 先向中心插值一半，再映射至有符号坐标。
    float2 xy = (v.uv.xy - 0.5) * float2(1, -1);
    float3 local = lerp(float3(0, 0, 1), float3(xy, sqrt(saturate(1 - dot(xy, xy)))),
        (0.5 - saturate(range * 0.1) * 0.45) * glaze.normal_scale);
    if (useDetail) {
        local.xy += primary.w * (2 * normalDetail.SampleBias(surfaceSampler, v.uv.zw, mipBias).xy - 1);
    }
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 mapped = mul(basis, local);
    float3 unit = all(mapped == 0) ? 0 : normalize(mapped);
    float3 reflected = reflect(-characterLight.xyz, unit);
    float alignment = saturate(dot(view, reflected));
    float3 delta = (reflected - view) * alignment * control.x;
    scalar += pow(alignment, 1024) * (min(scalar, control.z) - scalar) * control.x;
    mapped = mul(basis, local + (front ? 1 : -1) * mul(delta, basis));

    float coefficient = 0.5 - weight;
    float mask = 0.9 * control.y;
#ifndef BF_RIGID_GLAZED
    bfApplySurfaceLayer(asfloat(glaze.surface_words[0]), asfloat(glaze.surface_words[1]),
        asfloat(uint2(glaze.surface_words[3].w, glaze.surface_words[4].w)), asfloat(glaze.surface_words[5]),
        asfloat(glaze.surface_words[6]), asfloat(glaze.surface_words[7]), asfloat(glaze.surface_words[8]),
        glaze.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis, 1, 1,
        color, scalar, coefficient, mask, mapped);
#endif
    bfHeightFactors(glaze.collection_words[0], glaze.collection_words[1], heightEnabled,
        v.world.y, mask, color, coefficient, scalar);
    BfGBuffer result = bfProjectedOutput(mapped, view, float4(color, scalar), coefficient, mask, 1, 1);
    result.radiance.rgb = inverseHdrExposure * characterLight.w * asfloat(glaze.surface_words[first + 2].rgb);
    return result;
}
