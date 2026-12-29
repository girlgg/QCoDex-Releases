#define BF_DETAIL_LAYER
[[vk::binding(5, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(7, 1)]] Texture2D<float4> weightMap;
[[vk::binding(9, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(11, 1)]] Texture2D<float4> normalMap;
[[vk::binding(13, 1)]] Texture2D<float4> colorMap;
