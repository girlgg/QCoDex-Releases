// 4064d696 %36..51、fa5cca49 %24..40 共用的细节倍率与 Alpha 联合覆盖。
float bfCharacterRate(int slice) {
    return slice == 2 ? 2.6 : slice >= 3 && slice < 8 ? 1 : 0.5;
}

float bfCharacterCoverage(float alpha, float detail) {
    return max(alpha, detail + (1 - detail) * alpha);
}

// 4064d696。与表面共用区段和独立区段的资源寄存器不同，选择、采样与丢弃条件相同。
void bfSelectedCoverage(uint selector, float4 uv, uint4 words, float scale,
    Texture2DArray<float4> arrayMask, Texture2D<float4> firstMask, Texture2D<float4> secondMask,
    SamplerState repeatSampler) {
    int slice = 0;
    float alpha = 0;
    if (selector == 0) {
        slice = asint(words.x);
        alpha = firstMask.SampleBias(repeatSampler, uv.xy, mipBias).a;
    } else if (selector == 1) {
        slice = asint(words.y);
        alpha = secondMask.SampleBias(repeatSampler, uv.xy, mipBias).a;
    } else {
        discard;
    }
    float detail = arrayMask.SampleBias(repeatSampler,
        float3(uv.zw * 50 * scale * bfCharacterRate(slice), slice), mipBias).a;
    float combined = bfCharacterCoverage(alpha, detail);
    clip((words[2 + selector] != 0 ? alpha : combined) - 0.5);
}
