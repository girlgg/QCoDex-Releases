struct BfHeightParams {
    uint4 coverage_words[1];
    uint draw_flags;
    float height_threshold;
    uint part_height;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfHeightParams> params;

struct BfHeightVertex {
    float4 clip : SV_Position;
    float worldY : TEXCOORD0;
    nointerpolation float threshold : TEXCOORD1;
};

// 7160c2c8 %91、535543da %117。实例首字沿同一图元保持不变。
BfHeightVertex bfHeightVertex(BfVertex input, uint partSlot) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, 72);
    BfHeightVertex v;
    v.clip = p.clip;
    v.worldY = p.world.y;
    v.threshold = asfloat(instanceRecords.Load(p.address - 4));
    return v;
}

BfHeightVertex heightDepth(BfVertex input) {
    return bfHeightVertex(input, 0);
}

BfHeightVertex partHeightDepth(BfVertex input) {
    return bfHeightVertex(input, 2);
}

// 2bb88c93 %11..19。相等时与低于阈值同侧。
void heightCoverage(BfHeightVertex v) {
    if ((v.threshold < v.worldY) != (params.coverage_words[0].x != 0)) {
        discard;
    }
}
