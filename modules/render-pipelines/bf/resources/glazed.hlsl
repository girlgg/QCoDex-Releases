// 4e0385b4 使用 t1..5、t7，不要求部件索引或 t15。
struct BfGlazed {
    uint4 surface_words[11];
    uint4 collection_words[33];
    float normal_scale;
    float mask_scale;
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfGlazed> glaze;
[[vk::binding(1,1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(2,1)]] SamplerState surfaceSampler;
[[vk::binding(3,1)]] Texture2D<float4> weightMap;
[[vk::binding(5,1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(7,1)]] Texture2D<float4> normalDetail;
[[vk::binding(9,1)]] Texture2D<float4> primaryMask;
[[vk::binding(11,1)]] Texture2D<float4> secondaryMask;

BfLayeredVertex staticGlazed(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4));
    v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    float3x4 rows = bfObject(bfTransformBase(address, false, 0));
    v.origin = float3(rows[0].w, rows[1].w, rows[2].w);
    return v;
}
