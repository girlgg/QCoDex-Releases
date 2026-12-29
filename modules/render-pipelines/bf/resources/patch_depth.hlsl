[[vk::binding(0,1)]] cbuffer BfPatchCoverage {
    uint4 mask_words[2];
    uint patch_flags;
    uint draw_flags;
};
[[vk::binding(1,1)]] Texture2D<float4> layerMask;
[[vk::binding(2,1)]] SamplerState repeatSampler;
[[vk::binding(3,1)]] Texture2DArray<float4> layerArray;
[[vk::binding(5,1)]] Texture2D<float4> nx0;
[[vk::binding(6,1)]] SamplerState patchSampler;
[[vk::binding(7,1)]] Texture2D<float4> nx1;
[[vk::binding(9,1)]] Texture2D<float4> nx2;
[[vk::binding(11,1)]] Texture2D<float4> nx3;

struct BfPatchMaskVertex {
    float4 clip : SV_Position;
    float blue : TEXCOORD0;
    float4 uv : TEXCOORD1;
};

BfPatchMaskVertex bfPatchMask(BfVertex input, bool staticObject) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfPatchMaskVertex o;
#ifdef BF_DRAW_VIEW
    // 8f97e833 的四权重声明保留第二组物理流，权重仍从 t4 读取。
    uint slot = 6;
    o.clip = skinEightDepth(input);
#else
    // 223a6af4 的第二组物理槽仍在。流布局由着色程序决定，权重数只控制蒙皮。
    bool compact = (draw_flags & 0x4000u) != 0;
    uint slot = staticObject ? 2 : compact ? 4 : 6;
    if (staticObject) {
        o.clip = staticDepth(input);
    } else if (compact) {
        o.clip = skinDepth(input);
    } else {
        o.clip = skinEightDepth(input);
    }
#endif
    o.blue = float((streams.Load(bfStreamOffset(address, slot) + input.vertex * 4) >> 16) & 255) / 255;
    o.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, slot + 1) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, slot + 2) + input.vertex * 4)));
    return o;
}

BfPatchMaskVertex patchDepth(BfVertex input) {
    return bfPatchMask(input, false);
}

BfPatchMaskVertex staticPatchDepth(BfVertex input) {
    return bfPatchMask(input, true);
}

void patchCoverage(BfPatchMaskVertex i) {
    float alpha = 0;
    if (mask_words[0].w != 0) {
        float3 mask = layerMask.SampleBias(repeatSampler, i.uv.zw, mipBias).rgb;
        float3 layer = bfPatchLayer(i.uv.zw, mask, mask_words[0].xyz, asfloat(mask_words[1].x));
        alpha = layerArray.SampleBias(repeatSampler, layer, mipBias).a;
    } else {
        uint k = bfPatchIndex(i.blue);
        if ((patch_flags & (1u << k)) != 0) {
            if (k == 0) alpha = nx0.SampleBias(patchSampler, i.uv.xy, mipBias).a;
            else if (k == 1) alpha = nx1.SampleBias(patchSampler, i.uv.xy, mipBias).a;
            else if (k == 2) alpha = nx2.SampleBias(patchSampler, i.uv.xy, mipBias).a;
            else alpha = nx3.SampleBias(patchSampler, i.uv.xy, mipBias).a;
        }
    }
    clip(alpha - 0.5);
}
