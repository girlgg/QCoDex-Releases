// 99f9bd38 和 71990ff7。无体积介质、无距离淡出时的直接观察分支。
struct BfSelectorParameters {
    uint4 surface_words[8];
    uint4 instance_words[8];
    float4 selector_weights;
    uint draw_flags;
    uint selector_layout;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfSelectorParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState colorSampler;

struct BfSelectorVertex {
    float2 uv : TEXCOORD0;
    nointerpolation uint selector : TEXCOORD1;
    nointerpolation uint record : TEXCOORD2;
    float4 clip : SV_Position;
};

BfSelectorVertex bfSelectorVertex(BfVertex input, uint partSlot, bool matrixPart = false) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, 116, matrixPart);
    BfSelectorVertex v;
    v.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + 4 * input.vertex));
    v.selector = streams.Load(bfStreamOffset(p.address, 15) + 4 * input.vertex) & 255;
    v.record = p.address - 28;
    v.clip = p.clip;
    return v;
}

BfSelectorVertex selectorAlpha(BfVertex input) {
    return bfSelectorVertex(input, 10);
}

// e60e95af 的 t10 低 16 位索引三行部件矩阵。
BfSelectorVertex matrixSelector(BfVertex input) {
    return bfSelectorVertex(input, 10, true);
}

// 1c45b46c 直接读取放置矩阵，没有 t10 可见性测试。
BfSelectorVertex staticSelector(BfVertex input) {
    return bfSelectorVertex(input, 0);
}

// 89fcec2a，+28 的辅助调色板已并入主地址，+32 后为变换和软件流。
BfSelectorVertex bfSkinnedSelector(BfVertex input, uint stride) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    BfSelectorVertex v;
    v.record = (firstInstance + index) * stride;
    uint address = v.record + stride - 88;
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    precise float3 relative = bfSkinPoint(skin, base, bfSkinPosition(address, input.vertex)) - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    v.uv = bfHalf2(streams.Load(bfStreamOffset(address, 4) + 4 * input.vertex));
    v.selector = streams.Load(bfStreamOffset(address, 15) + 4 * input.vertex) & 255;
    return v;
}

BfSelectorVertex skinSelector(BfVertex input) {
    return bfSkinnedSelector(input, 120);
}

// bafcb5a3、e05c29df 和 88516f4c 的四权重蒙皮直接读取 +28 变换地址，t4 和 t15 读取 UV 和选择字。
BfSelectorVertex skinCompactSelector(BfVertex input) {
    return bfSkinnedSelector(input, 116);
}

// 46e8d435、af80ca5e 和 add42f70 %20..114。四路强度与八项门限来自实例，不把未激活通道改成可见。
float4 selectorForward(BfSelectorVertex v) : SV_Target0 {
    float4 weights = asfloat(instanceRecords.Load4(v.record + 4));
    float weight = v.selector < 4 ? saturate(weights[min(v.selector, 3u)]) : 0;
    float4 texel = colorMap.SampleBias(colorSampler, v.uv, mipBias);
    bool palette = params.surface_words[7].w != 0;
    float3 color = palette ? asfloat(params.surface_words[min(v.selector, 7u)].xyz) : texel.rgb;
    static const uint offsets[8] = {112, 20, 0, 24, 108, 100, 104, 96};
    float sum = 0;
    [unroll]
    for (uint i = 0; i < 8; ++i) {
        sum += saturate(2 * asfloat(instanceRecords.Load(v.record + offsets[i] + (offsets[i] >= 96 && params.selector_layout == 1 ? 4 : 0))));
    }
    float intensity = sum >= 5 ? 1 : 111111 * weight;
    float alpha = saturate(saturate(weight * 2) * (palette ? 1 : texel.w));
    return float4(color * intensity * alpha, alpha);
}
