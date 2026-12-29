struct TerrainMask {
    float4 mask_xz;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<TerrainMask> terrainMask;
[[vk::binding(1, 1)]] Texture2D<float4> holeMask;
[[vk::binding(2, 1)]] SamplerState holeSampler;

// 853e34b4 的有效遮罩分支。每个块单独绑定原始层零的 R8 或 BC4 页。
void terrainCoverage(TerrainDepthOutput input) {
    float2 uv = input.xz * terrainMask.mask_xz.xy + terrainMask.mask_xz.zw;
    if (holeMask.SampleLevel(holeSampler, uv, 0).x != 0) {
        discard;
    }
}
