// 215b6f7a、160dea01。精简深度分段从最后一个物理流读取半精度 UV。
[[vk::binding(0, 1)]] cbuffer BfCardMask {
    uint4 mask_words[1];
    uint dual_weights;
    uint draw_flags;
};
[[vk::binding(1, 1)]] Texture2D<float4> cardMap;
[[vk::binding(2, 1)]] SamplerState cardSampler;

struct BfCardMaskVertex {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

BfCardMaskVertex cardDepth(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfCardMaskVertex v;
    if (dual_weights != 0) {
        v.clip = skinEightDepth(input);
    } else {
        v.clip = skinDepth(input);
    }
    uint offset = bfStreamOffset(address, dual_weights != 0 ? 6 : 4);
    if ((draw_flags & 0x4000) != 0) {
        v.uv = asfloat(streams.Load2(offset + input.vertex * 8));
    } else {
        v.uv = bfHalf2(streams.Load(offset + input.vertex * 4));
    }
    return v;
}

void cardCoverage(BfCardMaskVertex input) {
    clip(cardMap.SampleBias(cardSampler, input.uv, mipBias).a * asfloat(mask_words[0].x) - 0.5);
}
