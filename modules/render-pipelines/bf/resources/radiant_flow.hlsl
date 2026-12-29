[[vk::binding(0, 1)]] cbuffer BfRadiantFlow {
    uint4 surface_words[2];
    uint4 collection_words[4];
};
[[vk::binding(1, 1)]] Texture2D<float4> flowMap;
[[vk::binding(2, 1)]] SamplerState clampSampler;
[[vk::binding(3, 1)]] Texture2D<float4> flowNoise;
[[vk::binding(4, 1)]] SamplerState repeatSampler;
[[vk::binding(5, 1)]] Texture2D<float4> spectrumMap;
[[vk::binding(6, 1)]] SamplerState clampUSampler;
[[vk::binding(7, 1)]] Texture2D<float4> borderNoise;
[[vk::binding(8, 1)]] SamplerState whiteSampler;

float4 radiantFlowForward(float2 uv : TEXCOORD0) : SV_Target0 {
    float4 flow = asfloat(surface_words[0]);
    float4 effects = asfloat(collection_words[1]);
    if (effectsTint.w != 0) {
        effects.rgb = asfloat(effectsTint.xyz);
    }
    float2 data = bfFlowPhases(flowMap, clampSampler, flowNoise, repeatSampler, uv, flow.xyz).xy;
    // 1118180d %60..84。两处偏移的横向速度与 86053e83 相反，s6 使用白边。
    float2 p = data * 0.25 + float2(35 * (uv.x + 0.1 * uv.y), 5 * uv.y * uv.y);
    float g = borderNoise.SampleBias(whiteSampler, p + float2(-0.15, 0.075) * renderTimeX, mipBias).g;
    float r = borderNoise.SampleBias(whiteSampler, p * 0.5 + float2(-0.075, 0.03) * renderTimeX, mipBias).r;

    // %85..128。查表使用未放大的信号，四次方使用放大后的值。加法混合的目标 Alpha 保持不变。
    float signal = data.x * data.x * 0.4 * effects.w * lerp(g, r, 0.5);
    float3 spectrum = spectrumMap.SampleBias(clampUSampler, float2(signal, 0.172), mipBias).rgb;
    float scaled = signal * 10000;
    float squared = scaled * scaled;
    float energy = squared * squared * 5.670372971e-8;
    float3 color = spectrum * spectrum * effects.rgb * characterLight.w * asfloat(surface_words[1].x);
    return float4(color * energy * saturate(flow.w * data.x), 0);
}
