#define BF_RADIAL_SURFACE 1
// d847147e 与 1b5b46ac。表面和运动的八个变形参数在读取阶段按位核对。
struct BfRadialSurface {
#ifdef BF_RADIAL_DETAIL
    uint4 surface_words[8];
#else
    uint4 surface_words[14];
#endif
    uint4 collection_words[33];
    uint layer_program;
    float detail_color_weight;
    float detail_normal_weight;
    uint draw_flags;
    float radial_value;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfRadialSurface> params;
[[vk::binding(1, 1)]] Texture2D<float4> detailNormalMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> detailColorMap;
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;
[[vk::binding(7, 1)]] Texture2D<float4> colorMap;
#ifndef BF_RADIAL_DETAIL
[[vk::binding(9, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(11, 1)]] Texture2D<float4> weightMap;
[[vk::binding(13, 1)]] Texture2D<float4> localSurfaceMap;
#endif
