#define BF_GROUND_TINT 1
#ifdef BF_TINT_DETAIL
#define BF_GROUND_TINT_DETAIL 1
[[vk::binding(20, 1)]] SamplerState groundSampler;
#elif defined(BF_COMPACT_TINT)
[[vk::binding(8, 1)]] SamplerState groundSampler;
#else
[[vk::binding(14, 1)]] SamplerState groundSampler;
#endif
