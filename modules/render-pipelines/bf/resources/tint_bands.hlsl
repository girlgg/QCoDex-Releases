#define BF_TINT_LAYER
#define BF_TINT_BANDS
[[vk::binding(1, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(3, 1)]] Texture2D<float4> weightMap;
[[vk::binding(5, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(7, 1)]] Texture2D<float4> normalMap;
[[vk::binding(9, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
