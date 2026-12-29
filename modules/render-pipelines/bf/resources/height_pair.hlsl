struct BfHeightParameters {
    uint4 surface_words[1];
    uint4 collection_words[33];
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfHeightParameters> params;

[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

// a749fa3a %25..56、%78..124、%137..152。t32.zw 提供标量与遮罩，反面翻转映射后的法线。
BfGBuffer heightPairGBuffer(BfTintVertex input, bool front : SV_IsFrontFace) {
    float3 color = colorMap.SampleBias(surfaceSampler, input.uv, mipBias).rgb;
    float4 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float3 normal = mul(float3x3(input.rowX, input.rowY, input.rowZ), bfProjectedNormal(packed.xy));
    float scalar = packed.z;
    float mask = params.surface_words[0].x != 0 ? packed.w : 0;
    float coefficient = 0.5;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[0].z != 0,
        input.world.y, mask, color, coefficient, scalar);
    return bfProjectedOutput(front ? normal : -normal, normalize(eye - input.world),
        float4(color, scalar), coefficient, mask, 1, 1);
}
