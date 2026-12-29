// 8c26406f %49..63、%829..859。独立视图使用单位距离可见度。
float4 softFlowVertex(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 0);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + 4 * input.vertex));
    return p.clip;
}

[[vk::binding(21, 0)]] Texture2D<float> opaqueDepth;

// s3 在同分辨率不透明深度上读取 LOD 0。按透视投影的 Z = A + B / distance 恢复距离。
float bfFlowSceneDepth(float2 pixel) {
    float depth = opaqueDepth.Load(int3(pixel, 0));
    return depthProjection.x / (depth - depthProjection.y);
}

// 86053e83 %25..71 与 1118180d %19..59。蓝通道偏移时间后按两个半周期混合。
float4 bfFlowPhases(Texture2D<float4> flowMap, SamplerState clampSampler, Texture2D<float4> flowNoise,
    SamplerState repeatSampler, float2 uv, float3 flow) {
    float t = (renderTimeX + flowNoise.SampleBias(repeatSampler, 0.3 * uv, mipBias).b) * flow.z;
    float2 delta = flow.xy * uv;
    float4 a = flowMap.SampleBias(clampSampler, uv + delta * frac(t), mipBias);
    float4 b = flowMap.SampleBias(clampSampler, uv + delta * frac(t + 0.5), mipBias);
    return lerp(a, b, 2 * abs(0.5 - frac(t)));
}
