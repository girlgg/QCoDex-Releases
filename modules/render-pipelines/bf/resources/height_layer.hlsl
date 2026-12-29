// 27309814，18d7a37f / 6860c8cc。按原始集合和两组曲线构造高度层。
[[vk::binding(0,1)]] cbuffer BfHeightLayer {
    uint4 surface_words[7];
    uint4 collection_words[33];
    uint layer_enabled;
    float normal_scale;
    uint draw_flags;
};
[[vk::binding(2,1)]] SamplerState layerSampler;
struct BfHeightVertex {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float originY : TEXCOORD2;
    float3 normal : TEXCOORD3;
    float4 clip : SV_Position;
};

BfHeightVertex staticHeightLayer(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    BfHeightVertex v;
    v.clip = p.clip;
    v.world = p.world;
    v.originY = p.rows[1].w;
    v.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 7) + input.vertex * 4));
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    v.normal = normalize(mul((float3x3)p.rows, n));
    return v;
}


BfGBuffer heightLayerGBuffer(BfHeightVertex v) {
    // %271..277，关闭层时保留原始法线、0.5 标量和黑色。%21..22 两个源均为 1。
    float3 mapped = v.normal;
    float3 color = 0;
    float scalar = 0.5;
    float coefficient = 0.5;
    float mask = 0;
    float4 controls = asfloat(uint4(surface_words[2].zw, surface_words[3].xy));
    float4 heights = asfloat(uint4(surface_words[3].zw, surface_words[4].xy));
    float4 slopes = asfloat(uint4(surface_words[4].zw, surface_words[5].xy));
    bfApplySurfaceLayer(asfloat(surface_words[0]), asfloat(surface_words[1]), asfloat(surface_words[2].xy),
        controls, heights, slopes, float4(asfloat(surface_words[5].zw), 0, 0), collection_words, layerSampler,
        v.world, v.world.y - v.originY, v.uv, normalize(v.normal), 1, 1, color, scalar, coefficient, mask, mapped);
    bfHeightFactors(collection_words[0], collection_words[1], surface_words[6].x != 0, v.world.y, 0,
        color, coefficient, scalar);
    return bfProjectedOutput(mapped, normalize(eye - v.world), float4(color, scalar), coefficient, 0, 1, 1);
}
