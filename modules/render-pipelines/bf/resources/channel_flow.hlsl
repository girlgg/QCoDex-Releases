[[vk::binding(0, 1)]] cbuffer BfChannelFlow {
    uint4 surface_words[6];
};
[[vk::binding(1, 1)]] Texture2D<float4> flowNoise;
[[vk::binding(2, 1)]] SamplerState repeatSampler;
[[vk::binding(3, 1)]] Texture2D<float4> flowPattern;
[[vk::binding(5, 1)]] Texture2D<float4> flowMap;
[[vk::binding(6, 1)]] SamplerState clampSampler;

// 86053e83 %25..71。噪声蓝通道偏移时间，两个相位都从原始 UV 计算。
float4 channelFlowForward(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target0 {
    float4 tint = asfloat(surface_words[0]);
    float4 fade = asfloat(surface_words[2]);
    float4 pattern = asfloat(surface_words[3]);
    float4 flow = asfloat(surface_words[4]);
    float4 data = bfFlowPhases(flowMap, clampSampler, flowNoise, repeatSampler, uv, flow.xyz);

    // %72..152。颜色图和两层滚动噪声调制线性项。通道选择只影响颜色，覆盖始终来自 Alpha。
    float3 base = saturate(flowPattern.SampleBias(repeatSampler, pattern.xy + pattern.zw * uv, mipBias).rgb);
    float2 p = data.xy + float2(35 * (uv.x + 0.1 * uv.y), 5 * uv.y * uv.y);
    float g = flowNoise.SampleBias(repeatSampler, p + float2(0.15, 0.075) * renderTimeX, mipBias).g;
    float r = flowNoise.SampleBias(repeatSampler, p * 0.5 + float2(0.075, 0.03) * renderTimeX, mipBias).r;
    float3 modulated = base * (0.75 + lerp(g, r, 0.5));
    uint channel = surface_words[1].w;
    float signal = data[channel < 4 ? channel : 0];
    float3 color = modulated * modulated * signal * tint.rgb +
        asfloat(surface_words[1].rgb) * exp2(log2(signal) * tint.w);

    // %153..205。此排列直接使用场景距离，纵横渐隐范围分别来自 xy 和 zw。
    float2 edge = saturate((uv.yx - fade.xz) / (fade.yw - fade.xz));
    float opacity = asfloat(surface_words[5].x) * data.a * edge.x * edge.y;
    opacity *= saturate(bfFlowSceneDepth(position.xy) * flow.w);
    float alpha = saturate(opacity * opacity);
    return float4(color * characterLight.w * alpha, alpha);
}
