float bfLayerRamp(float t) {
    t = saturate(t);
    return t * t * (3 - 2 * t);
}

#ifndef BF_DUAL_UV2
// 727f62ad %519..797、11c15364 %635..908。遮罩取混合前的值，附加法线使用几何基的第三列。
void bfApplySurfaceLayer(float4 maskCurve, float4 heightCurve, float2 routes, float4 controls,
    float4 heights, float4 slopeCurve, float4 limits, uint4 collection[33], SamplerState surfaceSampler,
    float3 world, float dy, float2 fourth, float3 zAxis, float a, float b,
    inout float3 color, inout float scalar, inout float coefficient, inout float mask, inout float3 mapped) {
    if (asuint(controls.x) == 0) {
        return;
    }
    float4 scales = asfloat(collection[2]);
    float4 multiplier = asfloat(collection[3]);
    float2 coords = asuint(controls.y) == 0 ? world.xz : fourth;
    float4 extra = localSurfaceMap.SampleBias(surfaceSampler, coords * scales.x, mipBias);
    float3 target = saturate(2 * exp2(0.5 * log2(extra.x)) * multiplier.rgb);
    float strength = 0;
    if (heights.y > 0) {
        float sampleWeight = weightMap.SampleBias(surfaceSampler, fourth, mipBias).x;
        float sampleHeight = heightCurveMap.SampleBias(surfaceSampler, coords * scales.y, mipBias).x;
        float curve = bfProjectedCurve(heightCurve, sampleHeight);
        float h = asuint(slopeCurve.y) != 0 ? dy : world.y;
        bool absolute = asuint(heights.w) == 0;
        bool useLimit = asuint(controls.z) == 0;
        float limit = useLimit ? controls.w : 0;
        float start = absolute ? 0 : limit - heights.x;
        float ramp = bfLayerRamp((h - start) / (limit - start));
        float facing = ramp * saturate(mapped.y * 0.5 + 0.5);
        float adjusted = lerp(curve, 1, bfLayerRamp((facing - slopeCurve.x) / (1 - slopeCurve.x)));
        float lo = 1 - heights.y;
        float hi = max(lo, 1 - slopeCurve.z);
        float total = adjusted * bfLayerRamp((facing - lo) / (hi - lo));
        if (absolute && limit != 0) {
            total += 1 - saturate(h / (limit + 0.0001));
        }
        uint route = asuint(routes.x);
        float source = route == 0 ? a : route == 1 ? b : 0;
        total += limits.y * bfProjectedCurve(maskCurve, 1 - source);
        float ceiling = 1;
        if (asuint(heights.z) != 0) {
            ceiling = bfLayerRamp((h - max(slopeCurve.w, limit) - limits.x) / -limits.x);
        }
        float factor = absolute ? 1 : ramp;
        // 727f62ad %694..710、6860c8cc %182..198。任一零标志都跳过集合高度分支。
        if (!absolute && !useLimit) {
            float2 range = asfloat(collection[1].zw);
            factor = 1 - saturate(2 * saturate((world.y - (range.y + range.x)) / (-2 * range.y)));
        }
        strength = saturate(total) * sampleWeight * ceiling * factor;
    }
    float opacity = multiplier.w * strength;
    color = lerp(color, target, opacity);
    scalar = lerp(scalar, extra.y, opacity);
    coefficient = lerp(coefficient, 0.5, opacity);
    mask -= opacity * mask;

    float3 extraNormal = bfProjectedNormal(extra.zw);
    float3 localAxis = lerp(float3(0, 0, 1), extraNormal, strength * 0.5 * routes.y);

    float3 xAxis = float3(zAxis.y * zAxis.y + zAxis.z * zAxis.z, -zAxis.x * zAxis.y, -zAxis.x * zAxis.z);
    float3 yAxis = float3(0, zAxis.z, -zAxis.y);
    float3 modified = normalize(localAxis.x * xAxis + localAxis.y * yAxis + localAxis.z * zAxis);
    float2 bounds = asfloat(collection[4].xy);
    mapped = lerp(mapped, modified, saturate((opacity - bounds.x) / (bounds.y - bounds.x)));
}
#endif
