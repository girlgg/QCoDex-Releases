// 27309814。独立深度区段只取一组遮罩纹理。原始 68、72 字节记录在上传时合并骨骼地址。
[[vk::binding(0,1)]] cbuffer BfCharacterMaskParameters {
#ifdef BF_MASK_SELECTOR
    uint4 mask_words[2];
#else
    uint4 mask_words[1];
#endif
    uint draw_flags;
};
[[vk::binding(1,1)]] Texture2DArray<float4> detailMask;
[[vk::binding(2,1)]] SamplerState maskSampler;
[[vk::binding(3,1)]] Texture2D<float4> surfaceMask;

#ifdef BF_MASK_SELECTOR
[[vk::binding(5,1)]] Texture2D<float4> alternateMask;
#endif

struct BfCharacterMaskVertex {
#ifdef BF_MASK_SELECTOR
    nointerpolation uint selector : TEXCOORD1;
#endif
    float4 clip : SV_Position;
    float4 uv : TEXCOORD0;
};

BfCharacterMaskVertex characterMaskDepth(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
#ifdef BF_MASK_SELECTOR
    bool compact = firstWeightsOnly != 0 && floatPosition == 0;
#else
    // 6c34abd5 用 Float3 和 t4/t5，ea0943d3 用 Half4 和 t6/t7，均只读四个权重。
    bool compact = (draw_flags & 0x4000u) != 0;
#endif
    uint slot = compact ? 4 : 6;
    BfCharacterMaskVertex v;
    if (compact) {
        v.clip = skinDepth(input);
    } else {
        v.clip = skinEightDepth(input);
    }
#ifdef BF_MASK_SELECTOR
    v.selector = streams.Load(bfStreamOffset(address, slot) + input.vertex * 4) & 255;
    ++slot;
#endif
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, slot) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, slot + 1) + input.vertex * 4)));
    return v;
}

// fa5cca49 %12..44。cb1.y 非零时跳过数组纹理读取。
void characterMaskCoverage(BfCharacterMaskVertex i) {
#ifdef BF_MASK_SELECTOR
    bfSelectedCoverage(i.selector, i.uv, mask_words[0], asfloat(mask_words[1].x),
        detailMask, surfaceMask, alternateMask, maskSampler);
#else
    float alpha = surfaceMask.SampleBias(maskSampler, i.uv.xy, mipBias).a;
    if (!mask_words[0].y) {
        int slice = asint(mask_words[0].x);
        float2 uv = i.uv.zw * 50 * asfloat(mask_words[0].z) * bfCharacterRate(slice);
        float detail = detailMask.SampleBias(maskSampler, float3(uv, slice), mipBias).a;
        alpha = bfCharacterCoverage(alpha, detail);
    }
    clip(alpha - 0.5);
#endif
}
