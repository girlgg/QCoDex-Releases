// 2ba7bd26 在染色贴图之后读取 t34..36。
#define BF_TINT_LAYER
[[vk::binding(5, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(7, 1)]] Texture2D<float4> weightMap;
[[vk::binding(9, 1)]] Texture2D<float4> localSurfaceMap;
