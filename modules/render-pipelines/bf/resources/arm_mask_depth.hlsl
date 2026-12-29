// 27309814，0f24113c 与 7a38a317。t1 的实例记录映射至公共实例缓冲。
[[vk::binding(1, 1)]] Texture2D<float4> armCoverageMap;
[[vk::binding(2, 1)]] SamplerState armSampler;

struct BfArmVertex {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

#ifdef BF_ARM_WIND
BfArmVertex armWindMaskDepth(BfVertex input) {
    const uint uvSlot = 8;
#else
BfArmVertex armMaskDepth(BfVertex input) {
    const uint uvSlot = 6;
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfArmVertex v;
#ifdef BF_ARM_WIND
    v.clip = skinWindDepth(input);
#else
    v.clip = skinEightDepth(input);
#endif
    v.uv = bfHalf2(streams.Load(bfStreamOffset(address, uvSlot) + input.vertex * 4));
    return v;
}

// 39b7bc46 %18..26。无瞄具时 1406920 取 (0,2,1)，500ac8d 初始化单像素红为零。
void armMaskCoverage(BfArmVertex input) {
    float visible = input.clip.z < 0.0 ? 0.0 : 1.0;
    clip(armCoverageMap.SampleBias(armSampler, input.uv, mipBias).r * visible - 0.5);
}

// 14be197e %12..14 仅判断开孔深度，没有材质遮罩。
void armCoverage(float4 position : SV_Position) {
    if (position.z < 0.0) {
        discard;
    }
}
