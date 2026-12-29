#define BF_COLOUR_DETAIL 1
#define BF_COLOUR_ATLAS 1
#ifdef BF_DUAL_DETAIL
[[vk::binding(19, 1)]] Texture2D<float4> colourIndirection;
[[vk::binding(21, 1)]] Texture2D<float4> terrainColourMap;
[[vk::binding(22, 1)]] SamplerState terrainColourSampler;
#else
[[vk::binding(15, 1)]] Texture2D<float4> colourIndirection;
[[vk::binding(17, 1)]] Texture2D<float4> terrainColourMap;
[[vk::binding(18, 1)]] SamplerState terrainColourSampler;
#endif
