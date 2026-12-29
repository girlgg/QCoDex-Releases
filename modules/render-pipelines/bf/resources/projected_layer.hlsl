// c8ddf81f、e8a0f76a 与 11c15364 保留放置原点以计算相对高度。
#define BF_PROJECTED_LAYER 1
[[vk::binding(21, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(23, 1)]] Texture2D<float4> weightMap;
[[vk::binding(25, 1)]] Texture2D<float4> localSurfaceMap;
