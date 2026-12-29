#ifdef BF_LAYER_UV4
#define BF_RIGID_SCROLL
#endif

// 5d6653a7 %10..35。cb1.z 为零才走 t33，cb1.w 仅参与 t32 的坐标选择。
void bfScrollMask(float2 uv, float2 secondary, bool shadowOnly, uint4 coverage_words,
    Texture2D<float4> coverageMap, SamplerState coverageSampler, Texture2D<float4> scrollingMap,
    SamplerState scrollingSampler) {
    float coverage;
    if (coverage_words.z != 0) {
        float2 coord = coverage_words.w != 0 ? uv : secondary;
        coverage = shadowOnly ? coverageMap.Sample(coverageSampler, coord).r
                              : coverageMap.SampleBias(coverageSampler, coord, mipBias).r;
    } else {
        float2 coord = uv + asfloat(coverage_words.xy) * phase;
        coverage = shadowOnly ? scrollingMap.Sample(scrollingSampler, coord).a
                              : scrollingMap.SampleBias(scrollingSampler, coord, mipBias).a;
    }
    if (coverage < 0.5) {
        discard;
    }
}
