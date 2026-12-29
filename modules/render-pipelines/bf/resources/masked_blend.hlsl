// 7bde9c60 的 t32..t41。第一组 UV 读取基础图和叠加表面，第二组读取遮罩和调制图。
[[vk::binding(1, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> weightMap;
[[vk::binding(5, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(7, 1)]] Texture2D<float4> detailMap;
[[vk::binding(9, 1)]] Texture2D<float4> modulationMap;
[[vk::binding(11, 1)]] Texture2D<float4> blendMask;
[[vk::binding(13, 1)]] Texture2D<float4> secondNormal;
[[vk::binding(15, 1)]] Texture2D<float4> secondColor;
[[vk::binding(17, 1)]] Texture2D<float4> firstNormal;
[[vk::binding(19, 1)]] Texture2D<float4> firstColor;
