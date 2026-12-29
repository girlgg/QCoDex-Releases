// 26dfce95 使用 s0 采样灯罩遮罩，s1 采样颜色、视差高度和分层表面。
#define BF_DIRECT_FIXTURE 1
[[vk::binding(1,1)]] Texture2D<float4> fixtureMask;
[[vk::binding(2,1)]] SamplerState fixtureSampler;
[[vk::binding(3,1)]] Texture2D<float4> fixtureColorMap;
[[vk::binding(19,1)]] Texture2D<float4> fixtureHeight;
