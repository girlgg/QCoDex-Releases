// 3f653ada。t33、t34 为第二、第一细节法线，t35、t36 按同一顺序存放细节颜色。
#define BF_DETAIL_LAYER
#define BF_DUAL_DETAIL
[[vk::binding(1, 1)]] Texture2D<float4> secondNormalMap;
[[vk::binding(3, 1)]] Texture2D<float4> firstNormalMap;
[[vk::binding(5, 1)]] Texture2D<float4> secondColorMap;
[[vk::binding(7, 1)]] Texture2D<float4> firstColorMap;
[[vk::binding(9, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(11, 1)]] Texture2D<float4> weightMap;
[[vk::binding(13, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(15, 1)]] Texture2D<float4> normalMap;
[[vk::binding(17, 1)]] Texture2D<float4> colorMap;
