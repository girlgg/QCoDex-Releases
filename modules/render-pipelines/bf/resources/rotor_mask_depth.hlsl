// 0602f161 与 78b8febe。相机和阴影使用同一组 64 字节常量及同一个覆盖程序。
struct BfRotorMask {
    uint4 coverage_words[4];
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfRotorMask> rotor;
[[vk::binding(1, 1)]] Texture2D<float4> coverageMap;
[[vk::binding(2, 1)]] SamplerState coverageSampler;
[[vk::binding(3, 1)]] Texture2D<float4> scrollingMap;

float4 rotorMaskDepth(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 2, 72);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    float3 axis = asfloat(rotor.coverage_words[1].xyz);
    float rate = bfRotorRate(p.address, 3, input.vertex, rotor.coverage_words[3].x, asfloat(rotor.coverage_words[2].w));
    float3x3 rotation = bfRotorMatrix(mul((float3x3)p.rows, axis), rate * phase);
    return bfRotorClip(bfRotorWorld(p, p.rows, asfloat(rotor.coverage_words[0].xyz), rotation));
}

void rotorCoverage(float2 uv : TEXCOORD0) {
    float value;
    if (rotor.coverage_words[0].w != 0) {
        value = coverageMap.SampleBias(coverageSampler, rotor.coverage_words[1].w != 0 ? uv : 0, mipBias).x;
    } else {
        float2 scroll = asfloat(rotor.coverage_words[2].xy);
        value = scrollingMap.SampleBias(coverageSampler, uv + phase * scroll, mipBias).a;
    }
    clip(value - 0.5);
}
