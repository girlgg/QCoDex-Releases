struct BfLeafDepth {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 clip : SV_Position;
};
struct BfLeafMask {
    uint4 coverage_words[1];
    uint draw_flags;
    uint plant_layout;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfLeafMask> params;
[[vk::binding(1, 1)]] Texture2D<float4> maskMap;
[[vk::binding(2, 1)]] SamplerState maskSampler;

BfLeafDepth bfLeafDepth(BfVertex input, uint partSlot, uint stride, uint normalSlot, bool matrixPart = false) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, stride, matrixPart);
    float3 n = bfHalf4(bfStreamOffset(p.address, normalSlot) + input.vertex * 8).xyz;
    BfLeafDepth result;
    result.world = p.world;
    result.normal = normalize(mul((float3x3)p.rows, n));
#ifdef BF_BRANCH_WIND
    result.normal = mul(p.branchRotation, result.normal);
#endif
    result.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, normalSlot + 1) + input.vertex * 4));
    result.clip = p.clip;
    return result;
}

#ifdef BF_WIND_LAYER
// 61f15468 的 t2 为风权重，t3 和 t4 分别提供法线和 UV。
BfLeafDepth windLeafDepth(BfVertex input) {
    BfLeafDepth v = bfLeafDepth(input, 0, 72, 3);
    BfRigidPosition p = bfRigidPosition(input, 0, 72);
    uint packed = streams.Load(bfStreamOffset(p.address, 2) + input.vertex * 4);
    float4 wind = winds[instanceRecords.Load(p.address - 4)].current;
    v.clip = bfClothClip(bfLayerWind(p.local, p.world, wind, packed, false));
    v.world = bfLayerWind(p.local, p.world, wind, packed, true);
    return v;
}
#endif

BfLeafDepth leafDepth(BfVertex input) {
    return bfLeafDepth(input, 0, 72, 3);
}

BfLeafDepth partLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 2, 72, 4);
}

// 5451efc9 %84、%122，t2 法线、t3 UV，无部件流。
BfLeafDepth staticLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 0, 68, 2);
}

// 2c6d0d71 的记录前缀占 4 字节。法线和 UV 的偏移分别在 +12 和 +16。
BfLeafDepth fixedLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 0, 72, 2);
}

// 032f38b7 的 t2 为部件索引，t3 和 t4 为法线与遮罩坐标。
BfLeafDepth matrixLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 2, 68, 3, true);
}

// decefbb2 的第 3 个流为风权重，法线和 UV 仍来自第 4、5 个流。
BfLeafDepth matrixWindLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 2, 72, 4, true);
}

BfLeafDepth rigidLeafDepth(BfVertex input) {
    return bfLeafDepth(input, 2, 68, 3);
}

// 8cd7d6e3 %269..310。独立深度只带一个颜色流，选择另一项时权重为零。
BfLeafDepth swayMaskDepth(BfVertex input) {
    BfLeafDepth d = bfLeafDepth(input, 0, 72, 3);
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = (firstInstance + index) * 72 + 4;
    float3 local = bfHalf4(bfStreamOffset(address, 1) + 8 * input.vertex).xyz;
    uint color = streams.Load(bfStreamOffset(address, 2) + 4 * input.vertex);
    float2 pair = float2(color & 255, (color >> 8) & 255) / 255;
    if (params.coverage_words[0].x != 0) {
        pair.x = 0;
    }
    d.world += bfLeafSway(local, d.normal, pair, winds[instanceRecords.Load(address - 4)].current);
    d.clip = bfClothClip(d.world);
    return d;
}

// b6f0701f %12..48。222d34fe 和 e38a4a2c 把角度开关与除数后移一个字。
void bfLeafClip(BfLeafDepth input, float value) {
    // d0ca4483 静风时保留原位置及法线，222d34fe 仍按 +4、+8 处理角度遮罩。
    uint2 angle = (params.plant_layout == 7 || params.plant_layout == 8) ? params.coverage_words[0].yz : params.coverage_words[0].xy;
    if (angle.x != 0) {
        float cosine = abs(dot(normalize(input.normal), normalize(eye - input.world)));
        value *= saturate(cosine / asfloat(angle.y));
    }
    clip(value - 0.5);
}

// 76fe9084 %16..52。cb1+0 关闭时，正反面均按视线夹角调制原始 R。
void billboardLeafCoverage(BfLeafDepth input) {
    float cosine = saturate(abs(dot(normalize(input.normal), normalize(eye - input.world))));
    float value = maskMap.SampleBias(maskSampler, input.uv, mipBias).x;
    clip(value * cosine - 0.5);
}

void leafCoverage(BfLeafDepth input) {
    bfLeafClip(input, maskMap.SampleBias(maskSampler, input.uv, mipBias).x);
}

// e025f4be 保留视角衰减，阴影读取不加相机 mip 偏置。
void leafAngleShadow(BfLeafDepth input) {
    bfLeafClip(input, maskMap.Sample(maskSampler, input.uv).x);
}
