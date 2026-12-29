// PS 92cc2467。深度和阴影排列各用自身 set0，阈值相等时保留片元。
void depthCoverage(float2 uv : TEXCOORD0) {
    float alpha = normalMap.SampleBias(normalSampler, uv, mipBias).a;
    if (saturate(asfloat(params.coverage_words[0].x) * alpha) > 0.5) {
        discard;
    }
}
