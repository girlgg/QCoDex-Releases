// 27309814。单目标 SDR 合成，主颜色按原尺寸输入。调色由静态预设选择，关闭附加视图和抖动。
[[vk::binding(0, 0)]] Texture2D<float4> mainTexture;
[[vk::binding(1, 0)]] SamplerState mainSampler;
struct BfDisplay {
    float4 exposure;
};
[[vk::binding(2, 0)]] ConstantBuffer<BfDisplay> display;

#ifdef BF_BLOOM
[[vk::binding(9, 0)]] Texture2D<float4> bloomTexture;
[[vk::binding(10, 0)]] cbuffer BloomParameters {
    float3 bloomTint;
};
#endif

#if defined(BF_FINAL_GRADE) || defined(BF_DISTORTION) || defined(BF_BLOOM)
cbuffer MergeView : register(b4) {
    float4 distortionPack : packoffset(c52);
    float materialView : packoffset(c96.x);
};
#endif

struct BfMergeVertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

// f3ab0642 %1..10。
BfMergeVertex mergeVertex(uint index : SV_VertexID) {
    BfMergeVertex result;
    result.uv = float2((index << 1) & 2, index & 2);
    result.position = float4(result.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return result;
}

// edf780d5 %11..26、%367..408、%441..443。预览曝光补偿转换为主颜色乘数。
float4 bfEncodeSdr(float2 uv) {
    float3 source = mainTexture.SampleLevel(mainSampler, uv, 0).rgb;
#ifdef BF_BLOOM
    // abfd4af7 %343..356、%418..427。启用 0x80，关闭额外镜头调制 0x200。
    [branch] if (materialView == 0) {
        source += bloomTexture.SampleLevel(mainSampler, uv, 0).rgb * bloomTint;
    }
#endif
    float3 x = max(source * exp2(display.exposure.x), 0);
#ifdef BF_FINAL_GRADE
    [branch] if (materialView == 0) {
        x = bfDisplayMap(bfFinalGrade(x), mainSampler);
    }
#endif
    float3 high = exp2(log2(abs(x)) * 0.416666657) * 1.05499995 - 0.0549999997;
    float3 encoded = select(x <= 0.00313080009, x * 12.9200001, high);
    return float4(saturate(encoded), 1);
}

float4 mergeSdr(BfMergeVertex input) : SV_Target0 {
    return bfEncodeSdr(input.uv);
}

#ifdef BF_DISTORTION
[[vk::binding(3, 0)]] Texture2D<float4> distortionTexture;

// 组 682 第 5 位置位、第 6 位清零。分量视图保留原始坐标。
float4 mergeDistortedSdr(BfMergeVertex input) : SV_Target0 {
    float2 uv = input.uv;
    [branch] if (materialView == 0) {
        float2 field = distortionTexture.SampleLevel(mainSampler, uv, 0).xy;
        uv += (2 * field - 1) * distortionPack.xy;
    }
    return bfEncodeSdr(uv);
}
#endif
