// 231dbb6e 无附加表面层，t32 与 t33 共享采样器。
#define BF_COMPACT_BANDS
#define BF_TINT_BANDS
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
