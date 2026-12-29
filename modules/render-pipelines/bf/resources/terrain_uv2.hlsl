#define BF_COLOUR_UV2 1
#define BF_COLOUR_DETAIL 1
#define BF_COLOUR_ATLAS 1
[[vk::binding(9, 1)]] Texture2D<float4> colourIndirection;
[[vk::binding(11, 1)]] Texture2D<float4> terrainColourMap;
[[vk::binding(12, 1)]] SamplerState terrainColourSampler;
