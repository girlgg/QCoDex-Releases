// b306fa10。只消费常驻页的颜色、表面和法线。
#define BF_GROUND_GRASS 1
[[vk::binding(6, 1)]] SamplerState terrainColourSampler;
[[vk::binding(13, 1)]] Texture2DArray<float2> groundNormal;
