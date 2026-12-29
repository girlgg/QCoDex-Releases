#define BF_PROJECTED_LAYER 1
[[vk::binding(1, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(3, 1)]] Texture2D<float4> weightMap;
[[vk::binding(5, 1)]] Texture2D<float4> localSurfaceMap;
