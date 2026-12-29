#define BF_DIRECT_UV4 1
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(5, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(7, 1)]] Texture2D<float4> weightMap;
[[vk::binding(9, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(11, 1)]] Texture2DArray<float4> detailMap;
[[vk::binding(13, 1)]] Texture2D<float4> layerMap;
