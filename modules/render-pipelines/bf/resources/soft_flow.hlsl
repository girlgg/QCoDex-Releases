[[vk::binding(0, 1)]] cbuffer BfSoftFlow {
    uint4 surface_words[4];
};
[[vk::binding(1, 1)]] Texture2D<float4> flowMap;
[[vk::binding(2, 1)]] SamplerState clampSampler;
[[vk::binding(3, 1)]] Texture2D<float4> flowNoise;
[[vk::binding(4, 1)]] SamplerState repeatSampler;

float4 bfFlowSample(float2 uv, float offset, float cycle) {
    float2 p = uv + offset + cycle * (float2(-0.04, 0.06) * cycle - offset);
    return flowMap.SampleBias(clampSampler, p, mipBias);
}

// b878ebdf %25..117。相隔半个周期的两次采样共用噪声偏移，先插值再逐通道取幂。
float4 softFlowForward(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target0 {
    float4 power = asfloat(surface_words[0]);
    float4 scale = asfloat(surface_words[1]);
    float4 fade = asfloat(surface_words[2]);
    float3 rates = asfloat(surface_words[3].xyz);
    float t = renderTimeX * scale.w;
    float red = flowNoise.SampleBias(repeatSampler, 2 * (uv + t * float2(-0.045, 0.0775)), mipBias).r;
    float green = flowNoise.SampleBias(repeatSampler, 2 * (uv + t * float2(-0.015, 0.02)), mipBias).g;
    float offset = red * green * rates.z;
    float cycle = frac(rates.y * renderTimeX);
    float4 sampleA = bfFlowSample(uv, offset, cycle);
    float4 sampleB = bfFlowSample(uv, offset, frac(cycle + 0.5));
    float4 data = lerp(sampleA, sampleB, 2 * abs(cycle - 0.5));
    float3 radiance = exp2(log2(data.rgb) * power.rgb) * scale.rgb;

    // %118..169。s3 的 LOD 0 点采样对应同分辨率像素。还原原生距离后再做深度差。
    float sceneZ = bfFlowSceneDepth(position.xy);
    float layerZ = depthProjection.w / position.w;
    float separation = saturate((sceneZ - layerZ) * power.w);
    float2 edge = saturate((uv - fade.xz) / (fade.yw - fade.xz));
    float alpha = saturate(data.a * rates.x * separation * edge.y * edge.x);
    return float4(radiance * characterLight.w * alpha, alpha);
}
