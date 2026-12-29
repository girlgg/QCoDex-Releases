#define BF_TINT_LAYER
[[vk::binding(7, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(9, 1)]] Texture2D<float4> weightMap;
[[vk::binding(11, 1)]] Texture2D<float4> localSurfaceMap;
