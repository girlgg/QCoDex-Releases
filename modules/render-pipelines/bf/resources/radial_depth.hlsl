struct BfRadialParams {
    uint4 coverage_words[3];
    uint draw_flags;
    float radial_value;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfRadialParams> params;
[[vk::binding(1, 1)]] Texture2D<float4> coverageMap;
[[vk::binding(2, 1)]] SamplerState coverageSampler;

struct BfRadialVertex {
    float4 clip : SV_Position;
    float4 mask : TEXCOORD0;
};

BfRadialVertex radialDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 2, 72);
    float4 c1 = asfloat(params.coverage_words[1]);
    float amount = asfloat(instanceRecords.Load(p.address - 4));
    float coverage;
    float3 offset = bfRadialOffset(p.local, (float3x3)p.rows, asfloat(params.coverage_words[0].xyz),
        c1.x, amount, c1.w, asfloat(params.coverage_words[2].x), coverage);
    float3 world = (bfTransform(p.rows, p.local) + mul((float3x3)p.rows, offset)) * p.enabled;
    precise float3 relative = world - eye;
    BfRadialVertex v;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    v.mask = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + input.vertex * 4)), amount, coverage);
    return v;
}

// e71d8c7f %18..40、f0f5155a %15..37。阈值表按屏幕 X 为高两位寻址。
void bfRadialCoverage(BfRadialVertex v, float weight) {
    static const float thresholds[16] = {1, 9, 3, 11, 13, 5, 15, 7, 4, 12, 2, 10, 16, 8, 14, 6};
    uint2 cell = uint2(max(0, v.clip.xy)) & 3;
    float x = saturate(v.mask.z * 10 * weight);
    clip(1.5 * saturate(x * x * (3 - 2 * x)) - 0.5 - thresholds[cell.x * 4 + cell.y] / 17);
}

void radialCoverage(BfRadialVertex v) {
    float2 uv = params.coverage_words[0].w != 0 ? v.mask.xy : 0;
    bfRadialCoverage(v, coverageMap.SampleBias(coverageSampler, uv, mipBias).r);
}

void radialShadow(BfRadialVertex v) {
    float2 uv = params.coverage_words[0].w != 0 ? v.mask.xy : 0;
    bfRadialCoverage(v, coverageMap.Sample(coverageSampler, uv).r);
}
