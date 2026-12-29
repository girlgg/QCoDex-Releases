#define BF_ARRAY_PROJECTED
#ifdef BF_COMPACT_ARRAY
[[vk::binding(21, 1)]] Texture2D<float4> arrayMask;
[[vk::binding(22, 1)]] SamplerState arrayMaskSampler;
[[vk::binding(23, 1)]] Texture2DArray<float4> arrayColor;
[[vk::binding(25, 1)]] Texture2DArray<float4> arrayNormal;

#else
[[vk::binding(27, 1)]] Texture2D<float4> arrayMask;
[[vk::binding(28, 1)]] SamplerState arrayMaskSampler;
[[vk::binding(29, 1)]] Texture2DArray<float4> arrayColor;
[[vk::binding(31, 1)]] Texture2DArray<float4> arrayNormal;

#endif
// f18766f1 %48..59、%626..756、%785..800。8 禁用数组，1、2、5 改变蓝通道用途。
void bfApplyProjectedArray(float2 uv, float weight, float3x3 basis, int slice,
    float3 tint, float2 maskScale, float2 scale, float4 controls, SamplerState surfaceSampler,
    inout float4 color, inout float3 mapped, inout float coverage, inout float a, inout float b) {
    float mask = arrayMask.SampleBias(arrayMaskSampler, uv * maskScale, mipBias).x;
    float3 coord = float3(uv * scale, slice);
    float4 packed = arrayNormal.SampleBias(surfaceSampler, coord, mipBias);
    if (mask + 0.5 - controls.y < 0.5 && slice != 8) {
        float level = saturate(abs(packed.w) + (1 - controls.x) * mask);
        float x = saturate((level - controls.y) / (1 - controls.y));
        float t = x * x * (3 - 2 * x);
        float amount = saturate((t - 0.8) * -1.66666663);
        amount *= asuint(controls.z) != 0 ? weight : 1;
        float4 layer = arrayColor.SampleBias(surfaceSampler, coord, mipBias);
        layer.rgb = lerp(layer.rgb, 2 * layer.rgb * tint, slice == 5 ? packed.z : 1);
        color = lerp(color, layer, amount);
        bool useCoverage = slice == 1 || slice == 2;
        mapped = lerp(mapped, mul(basis, bfProjectedNormal(packed.xy)), amount);
        coverage = lerp(coverage, useCoverage ? packed.z : 0, amount);
        a = lerp(a, 1, amount);
        b = lerp(b, useCoverage || slice == 5 ? 1 : packed.z, amount);
    }
}
