// 高度层、玻璃、地面和打包层共用 t32..34 纹理顺序。
[[vk::binding(1, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(3, 1)]] Texture2D<float4> weightMap;
[[vk::binding(5, 1)]] Texture2D<float4> localSurfaceMap;
