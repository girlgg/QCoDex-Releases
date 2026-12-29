#if defined(BF_GROUND_BLEND_UV2)
[[vk::binding(20, 1)]] SamplerState terrainColourSampler;
#define BF_GROUND_SLOT(x) [[vk::binding(x - 4, 1)]]
#elif defined(BF_GROUND_MASKED_DETAIL) && defined(BF_COLOUR_UV2)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 8, 1)]]
#elif defined(BF_DUAL_UV2)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 2, 1)]]
#elif defined(BF_GROUND_PAIR)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 14, 1)]]
#elif defined(BF_GROUND_UV2) && defined(BF_COLOUR_ATLAS)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 6, 1)]]
#elif defined(BF_GROUND_UV2)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 10, 1)]]
#elif defined(BF_DECAL_INPUTS)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 20, 1)]]
#elif defined(BF_DUAL_DETAIL) && defined(BF_GROUND_MASK)
#define BF_GROUND_SLOT(x) [[vk::binding(x + 2, 1)]]
#elif defined(BF_DUAL_DETAIL)
#define BF_GROUND_SLOT(x) [[vk::binding(x + 4, 1)]]
#elif defined(BF_GROUND_LOCAL_MASK)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 6, 1)]]
#elif defined(BF_GROUND_BLEND)
[[vk::binding(26, 1)]] SamplerState terrainColourSampler;
#define BF_GROUND_SLOT(x) [[vk::binding(x + 2, 1)]]
#elif defined(BF_GROUND_LOCAL)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 4, 1)]]
#elif defined(BF_GROUND_BASE) || defined(BF_GROUND_GRASS)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 18, 1)]]
#elif defined(BF_GROUND_LAYER) || defined(BF_GROUND_MASKED_DETAIL)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 12, 1)]]
#elif defined(BF_GROUND_TINT_DETAIL)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 4, 1)]]
#elif defined(BF_GROUND_TINT) && defined(BF_COMPACT_TINT)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 16, 1)]]
#elif defined(BF_GROUND_TINT)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 10, 1)]]
#elif defined(BF_GROUND_MASK)
#define BF_GROUND_SLOT(x) [[vk::binding(x - 2, 1)]]
#else
#define BF_GROUND_SLOT(x) [[vk::binding(x, 1)]]
#endif
BF_GROUND_SLOT(23) Texture2D<float4> groundIndirection;
BF_GROUND_SLOT(25) Texture2DArray<float4> groundCoverage;
BF_GROUND_SLOT(27) Texture2DArray<float4> groundColor;
BF_GROUND_SLOT(29) Texture2DArray<float4> groundSurface;

float3 bfGroundUV(float2 p) {
    float3 uv;
    if (!bfGroundAddress(p, groundIndirection, groundCoverage, uv)) {
        discard;
    }
    return uv;
}
