#define BF_COMPACT_BLEND 1
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(1, 1)]] Texture2D<float4> detailMap;
[[vk::binding(3, 1)]] Texture2D<float4> modulationMap;
[[vk::binding(5, 1)]] Texture2D<float4> blendMask;
[[vk::binding(7, 1)]] Texture2D<float4> secondNormal;
[[vk::binding(9, 1)]] Texture2D<float4> secondColor;
[[vk::binding(11, 1)]] Texture2D<float4> firstNormal;
[[vk::binding(13, 1)]] Texture2D<float4> firstColor;
