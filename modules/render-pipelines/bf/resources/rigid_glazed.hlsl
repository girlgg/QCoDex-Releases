// 0e01ec1d 的 t1 为 Float3，t10 提供部件位，t5 为第二组 UV。
#define BF_RIGID_GLAZED 1
struct BfGlazed {
    uint4 surface_words[5];
    uint4 collection_words[33];
    float normal_scale;
    float mask_scale;
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfGlazed> glaze;
[[vk::binding(1,1)]] Texture2D<float4> normalDetail;
[[vk::binding(2,1)]] SamplerState surfaceSampler;
[[vk::binding(3,1)]] Texture2D<float4> primaryMask;
[[vk::binding(5,1)]] Texture2D<float4> secondaryMask;

BfLayeredVertex rigidGlazed(BfVertex input) {
    BfLayeredVertex v = bfDetailVertex(input, true, false);
    float3x4 rows = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    v.origin = float3(rows[0].w, rows[1].w, rows[2].w);
    return v;
}
