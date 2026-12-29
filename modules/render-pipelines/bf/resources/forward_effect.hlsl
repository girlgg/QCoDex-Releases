// f64be232、08be7209 共用 t1 的 Half4 位置和 68 字节实例，后者另读 t4。
// 当前视图关闭参与介质与天空雾。%369..372 取 (0,0,0,1)，%384 为零，
// %823..828 的散射和不透明度均为零。天空距离衰减曲线为零，曝光乘数为一。
[[vk::binding(0,1)]] cbuffer BfEffectParameters {
    uint4 surface_words[1];
    uint draw_flags;
};
[[vk::binding(1,1)]] Texture2D<float4> streakMask;
[[vk::binding(2,1)]] SamplerState streakSampler;

float4 gateVertex(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 0).clip;
}

float4 streakVertex(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 0);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + 4 * input.vertex));
    return p.clip;
}

// b26f8e2e %12..27，关闭时连同目标 alpha 的贡献一起归零。
float4 gateForward() : SV_Target0 {
    float active = float(surface_words[0].x != 0);
    return float4(active, 0, 0, active);
}

// 15e29843 %20..54。幂函数取原始 1-v，平方分量单独饱和。
float4 streakForward(float2 uv : TEXCOORD0) : SV_Target0 {
    float y = 1 - uv.y;
    float mask = streakMask.SampleBias(streakSampler, float2(uv.x, uv.y + 100 * renderTimeX), mipBias).r;
    float alpha = saturate(exp2(8 * log2(y)) * saturate(y * y) * mask);
    float3 radiance = float3(0.672443151, 0.208636865, 0.0251868591) * asfloat(surface_words[0].x);
    return float4(radiance * alpha, alpha);
}
