// 49de1970 由 t35 混合已有地表，不读高度页。
#define BF_GROUND_MASKED_DETAIL 1
#define BF_GROUND_MASK 1
#define BF_COLOUR_UV2 1
#define BF_COLOUR_DETAIL 1
#define BF_COLOUR_ATLAS 1
[[vk::binding(9, 1)]] Texture2D<float4> colourIndirection;
[[vk::binding(11, 1)]] Texture2D<float4> terrainColourMap;
[[vk::binding(12, 1)]] SamplerState terrainColourSampler;
