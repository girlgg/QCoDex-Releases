#define BF_TINT_DETAIL 1
// 3d2c0de4 %657、680、696 依次取 t40、t39、t38。
[[vk::binding(13, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(15, 1)]] Texture2D<float4> weightMap;
[[vk::binding(17, 1)]] Texture2D<float4> localSurfaceMap;
