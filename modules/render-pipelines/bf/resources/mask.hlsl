// 27309814，VS 483a19d9 和 92e36296。带部件位图时 t2 保留部件号，UV 顺延至 t3。
struct BfMaskVertex {
    float2 uv : TEXCOORD0;
    float4 clip : SV_Position;
};

BfMaskVertex bfMaskVertex(BfVertex input, uint slot) {
    BfRigidPosition p = bfRigidPosition(input, slot == 2 ? 0 : 2);
    BfMaskVertex output;
    output.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, slot) + input.vertex * 4));
    output.clip = p.clip;
    return output;
}

#ifdef BF_PART_TRANSFORMS
// 030fc078 %14..23、%77..87。t2 低 16 位索引部件矩阵，t3 为半精度 UV。
BfMaskVertex matrixMaskDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 2, 68, true);
    BfMaskVertex output;
    output.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + input.vertex * 4));
    output.clip = p.clip;
    return output;
}
#endif

BfMaskVertex staticMaskDepth(BfVertex input) {
    return bfMaskVertex(input, 2);
}

BfMaskVertex partMaskDepth(BfVertex input) {
    return bfMaskVertex(input, 3);
}

// 5ec97920 的位置与部件位图不变，%14..23 改读 t4。
BfMaskVertex partMaskDepthUV4(BfVertex input) {
    return bfMaskVertex(input, 4);
}

[[vk::binding(1, 1)]] Texture2D<float4> coverageMap;
[[vk::binding(2, 1)]] SamplerState coverageSampler;

// PS f37b827b，%8..11。阈值相等时保留，相机偏置来自 cb4[100].w。
void maskCoverage(float2 uv : TEXCOORD0) {
    if (coverageMap.SampleBias(coverageSampler, uv, mipBias).r < 0.5) {
        discard;
    }
}

// e22203d5 独立投影不读取相机 mip 偏置。
void shadowCoverage(float2 uv : TEXCOORD0) {
    if (coverageMap.Sample(coverageSampler, uv).r < 0.5) {
        discard;
    }
}

// 198c982a 与 e22203d5 仅在采样分量上不同。
void alphaShadow(float2 uv : TEXCOORD0) {
    clip(coverageMap.Sample(coverageSampler, uv).a - 0.5);
}

// b8793385 %8..11 取 alpha。
void alphaCoverage(float2 uv : TEXCOORD0) {
    if (coverageMap.SampleBias(coverageSampler, uv, mipBias).a < 0.5) {
        discard;
    }
}

[[vk::binding(0, 1)]] cbuffer BfMaskParameters {
    uint4 coverage_words;
};
[[vk::binding(3, 1)]] Texture2D<float4> scrollingMap;
[[vk::binding(4, 1)]] SamplerState scrollingSampler;

// 1090a04e %6..17。开关为零时使用 cb1.y 的独立 mip 偏置。
void biasedAlphaCoverage(float2 uv : TEXCOORD0) {
    if (coverage_words.x == 0 && coverageMap.SampleBias(coverageSampler, uv, asfloat(coverage_words.y)).a < 0.5) {
        discard;
    }
}

void bfScroll(float2 uv, float2 secondary, bool shadowOnly) {
    bfScrollMask(uv, secondary, shadowOnly, coverage_words, coverageMap, coverageSampler, scrollingMap, scrollingSampler);
}

void scrollCoverage(float2 uv : TEXCOORD0) {
    bfScroll(uv, 0, false);
}

struct BfDualMaskVertex {
    float4 uv : TEXCOORD0;
    float4 clip : SV_Position;
};

// 4ac72f2e %14..32 读取 t2 与 t3 各一组 Half2，位置按 Float3 读取。
BfDualMaskVertex bfDualMask(BfVertex input, uint slot, uint partSlot, bool matrixPart = false) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, 68, matrixPart);
    BfDualMaskVertex result;
    result.clip = p.clip;
    result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, slot) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, slot + 1) + input.vertex * 4)));
    return result;
}

BfDualMaskVertex staticScrollDepth(BfVertex input) {
    return bfDualMask(input, 2, 0);
}

// 75938e9c %14..32 读 t3、t4，但与 808572d6 相同，不读取部件位图。
BfDualMaskVertex shiftedScrollDepth(BfVertex input) {
    return bfDualMask(input, 3, 0);
}

// 29aec586 %14..32 读取 t3、t4，%48..68 使用 t2 部件位图。
BfDualMaskVertex partScrollDepth(BfVertex input) {
    return bfDualMask(input, 3, 2);
}

#ifdef BF_PART_TRANSFORMS
// 1b57caf3 保留 t3、t4 两组坐标，t2 选择三行部件矩阵。
BfDualMaskVertex matrixScrollDepth(BfVertex input) {
    return bfDualMask(input, 3, 2, true);
}
#endif

// 31876bb4 %14..20 选择第二组 UV。
void dualScrollCoverage(float4 uv : TEXCOORD0) {
    bfScroll(uv.xy, uv.zw, false);
}

// 67b20d2f %12..35。投影保留两组 UV，不叠加相机的 mip 偏置。
void dualShadowScroll(float4 uv : TEXCOORD0) {
    bfScroll(uv.xy, uv.zw, true);
}

// e281bd04 两路均使用 Sample。
void shadowScroll(float2 uv : TEXCOORD0) {
    bfScroll(uv, 0, true);
}
