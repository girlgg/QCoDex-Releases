// ca86cde6。68 字节记录，半精度位置、基向量和 UV0。独立视图使用单位距离可见度。
BfLayeredVertex scrollMaskVertex(BfVertex input) {
    return bfLayeredVertex(input, false, 68, false);
}

struct BfScrollMask {
    uint4 surface_words[3];
    float2 scroll_rate;
    float2 signal_scale;
    float mask_warp;
    float signal_warp;
    float signal_power;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfScrollMask> maskParams;
[[vk::binding(1, 1)]] Texture2D<float4> coordinates;
[[vk::binding(2, 1)]] SamplerState repeatSampler;
[[vk::binding(3, 1)]] Texture2D<float4> coverageMap;
[[vk::binding(4, 1)]] SamplerState clampVSampler;
[[vk::binding(5, 1)]] Texture2D<float4> signalMap;

float2 bfWarpCoordinates(float2 uv, float weight) {
    return lerp(uv, coordinates.SampleBias(repeatSampler, uv, mipBias).xy, weight);
}

float4 scrollMaskForward(BfLayeredVertex v) : SV_Target0 {
    // 47e4bcbe %124..181。四个独立开关选择参与加和的分量，只有光照输入截断到一。
    float2 uv = v.uv.xy;
    float2 p = uv * maskParams.signal_scale + float2(0.0056 * phase, 0);
    float4 channels = signalMap.SampleBias(repeatSampler, bfWarpCoordinates(p, maskParams.signal_warp), mipBias);
    float signal = exp2(log2(dot(channels, float4(maskParams.surface_words[1] != 0))) * maskParams.signal_power);
    float3 color = saturate(signal).xxx;
    float3 normal = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, 0.5, 0.04), 1);
    }
    float3 view = normalize(eye - v.world);
    float3 light = bfTransparentLighting(v.world, normal, view, color, 0.04, 0, 0.5, saturate(dot(normal, view)), 1);

    // %5079..5134。t33.g 使用 s1，滚动后的 t33.r 使用仅 V 轴钳制的 s3。
    float shape = coverageMap.SampleBias(repeatSampler, uv, mipBias).g;
    float2 q = bfWarpCoordinates(uv + phase * maskParams.scroll_rate, maskParams.mask_warp);
    float mask = coverageMap.SampleBias(clampVSampler, q, mipBias).r;
    float alpha = saturate(exp2(log2(shape) * 0.8) * signal * exp2(log2(mask)));
    return float4((49152.0 * characterLight.w * color + light) * alpha, alpha);
}
