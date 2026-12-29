// 3300a596。在未破坏状态下 %359 为零，t32 和距离场、破坏图集不进入任何附件。
#define BF_GROUND_BLEND 1
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(1, 1)]] Texture2D<float4> thirdNormalMap;
[[vk::binding(3, 1)]] Texture2D<float4> secondNormalMap;
[[vk::binding(5, 1)]] Texture2D<float4> blendMap;
[[vk::binding(7, 1)]] Texture2D<float4> thirdColorMap;
[[vk::binding(9, 1)]] Texture2D<float4> secondColorMap;
[[vk::binding(11, 1)]] Texture2D<float4> baseNormalMap;
[[vk::binding(13, 1)]] Texture2D<float4> baseColorMap;
#ifndef BF_GROUND_BLEND_UV2
[[vk::binding(15, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(17, 1)]] Texture2D<float4> weightMap;
[[vk::binding(19, 1)]] Texture2D<float4> localSurfaceMap;
#endif
