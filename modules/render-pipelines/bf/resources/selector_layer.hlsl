// f55792a0。t35 的颜色和标量按选择字或透明度叠加，t36 另行控制染色曲线。
struct BfSelectorLayerParameters {
    uint4 surface_words[11];
    uint4 collection_words[33];
    uint layer_program;
    float mask_start;
    float overlay_scalar;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfSelectorLayerParameters> params;
[[vk::binding(7, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(9, 1)]] Texture2D<float4> maskMap;
[[vk::binding(11, 1)]] Texture2D<float4> baseColorMap;
[[vk::binding(13, 1)]] Texture2D<float4> baseNormalMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(10, 1)]] SamplerState maskSampler;

BfGBuffer selectorLayerGBuffer(BfProjectedVertex v) {
    uint4 f = params.surface_words[8];
    uint4 g = params.surface_words[9];
    float4 overlay = overlayMap.SampleBias(surfaceSampler, v.uv.zw, mipBias);
    float2 uv = v.uv.xy;
    if (params.surface_words[10].y != 0) {
        float s, c;
        sincos(radians(asfloat(g.w)), s, c);
        uv = float2(c * v.world.x - s * v.world.z, c * v.world.z + s * v.world.x)
            * asfloat(params.surface_words[10].x);
    }
    float4 color = baseColorMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 data = baseNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    float3 tint = asfloat(params.surface_words[3].xyz);
    color.rgb = lerp(color.rgb, g.x == 0 ? 2 * color.rgb * tint : tint, (1 - data.z) * data.w);
    float overlayWeight = 0;
    if (f.x != 0) {
        if (f.y != 0) {
            overlayWeight = v.selector == 1 ? 1 : 0;
            if (v.selector == 1) {
                color = float4(overlay.rgb, overlay.w * asfloat(f.w));
            }
        } else {
            overlayWeight = overlay.w;
            color.rgb = lerp(color.rgb, overlay.rgb, overlay.w);
            color.w += asfloat(f.w) * overlay.w;
        }
    }
    // %128..216。遮罩按 UV 第三组采样，路由在局部层混合前确定。
    float sampleMask = maskMap.SampleBias(maskSampler, v.extra.xy, mipBias).x;
    float weight = bfLayerRamp((sampleMask - asfloat(params.surface_words[7].w)) / asfloat(f.z));
    color.rgb = lerp(color.rgb, asfloat(params.surface_words[2].xyz), weight * (1 - data.z));
    float3 local = bfProjectedNormal(data.xy);
    float3 mapped = float3(dot(local, v.rowX), dot(local, v.rowY), dot(local, v.rowZ));
    float channel = lerp(data.z, 0.1, saturate(overlayWeight + weight));
    float coverage = g.y == 0 ? channel : g.y <= 2 ? asfloat(g.z) : 0;
    float a = g.y == 1 ? channel : 1;
    float b = g.y == 2 ? channel : 1;
    float coefficient = 0.5;
    float2 routes = asfloat(uint2(params.surface_words[2].w, params.surface_words[3].w));
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), routes,
        asfloat(params.surface_words[4]), asfloat(params.surface_words[5]), asfloat(params.surface_words[6]),
        asfloat(params.surface_words[7]), params.collection_words, surfaceSampler, v.world, v.world.y - v.originY,
        v.extra.zw, normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z)), a, b, color.rgb, color.w,
        coefficient, coverage, mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[7].z != 0,
        v.world.y, coverage, color.rgb, coefficient, color.w);
    return bfProjectedOutput(mapped, normalize(eye - v.world), color, coefficient, coverage, a, b);
}
