struct BfHeightParameters {
    uint4 surface_words[1];
    uint4 collection_words[33];
    uint draw_flags;
    uint layer_program;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfHeightParameters> params;

// 5b114d7c %10..55。无图像输入，RT1.rgb 固定为零，标量和系数均从 0.5 开始。
BfGBuffer heightBlackGBuffer(float3 world : TEXCOORD0, float3 normal : TEXCOORD1) {
    float3 color = 0;
    float scalar = 0.5;
    float coefficient = 0.5;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[0].y != 0,
        world.y, 0, color, coefficient, scalar);
    return bfProjectedOutput(normal, normalize(eye - world), float4(color, scalar), coefficient, 0, 1, 1);
}
