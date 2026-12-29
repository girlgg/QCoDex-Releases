// fd5d1ce5。原生 t33..38 为两组细节与主表面，无附加高度叠层。
#define BF_DUAL_UV2 1
#define BF_DUAL_DETAIL 1
#define BF_GROUND_UV2 1
#define BF_COLOUR_UV2 1
#define BF_COLOUR_DETAIL 1
#define BF_COLOUR_ATLAS 1
[[vk::binding(1, 1)]] Texture2D<float4> secondNormalMap;
[[vk::binding(3, 1)]] Texture2D<float4> firstNormalMap;
[[vk::binding(5, 1)]] Texture2D<float4> secondColorMap;
[[vk::binding(7, 1)]] Texture2D<float4> firstColorMap;
[[vk::binding(9, 1)]] Texture2D<float4> normalMap;
[[vk::binding(11, 1)]] Texture2D<float4> colorMap;
[[vk::binding(13, 1)]] Texture2D<float4> colourIndirection;
[[vk::binding(15, 1)]] Texture2D<float4> terrainColourMap;
[[vk::binding(16, 1)]] SamplerState terrainColourSampler;
