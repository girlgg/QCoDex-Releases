// 27309814 组 705，d2d3bb50。8×32 个输出共享 74 行水平卷积，保留浮点中间值。
[[vk::binding(0, 0)]] Texture2D<float4> inputColor;
[[vk::binding(1, 0)]] SamplerState linearClamp;
[[vk::binding(2, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> nextLevel;
groupshared float3 horizontal[74][8];

[numthreads(8, 8, 1)]
void expandGaussianBase(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    nextLevel.GetDimensions(width, height);
    if (id.x < width && id.y < height) {
        nextLevel[id.xy] = float4(inputColor[id.xy].rgb, 1);
    }
}

float gaussianWeight(float offset) {
    return exp2(-0.1803368777 * (offset * offset));
}

[numthreads(8, 32, 1)]
void buildGaussianLevel(uint3 group : SV_GroupID, uint3 local : SV_GroupThreadID) {
    uint2 size, dst;
    inputColor.GetDimensions(size.x, size.y);
    nextLevel.GetDimensions(dst.x, dst.y);
    uint2 pixel = group.xy * uint2(8, 32) + local.xy;
    float2 center = (float2(pixel) + 0.5) * (float2(size) / float2(dst));
    float2 start = float2(pixel * 2) - 4.5;
    float2 inverse = rcp(float2(size));

    // %30..127。相邻两个水平样本按权重合并，奇数尺寸仍使用源和目标的实际比例。
    float2 taps[6];
    float sum = 0;
    [unroll]
    for (uint j = 0; j < 6; ++j) {
        float x = start.x + 2 * j;
        float a = gaussianWeight(x - center.x);
        float b = gaussianWeight(x + 1 - center.x);
        taps[j] = float2((x + b / (a + b)) * inverse.x, a + b);
        sum += a + b;
    }
    for (uint row = local.y; row < 74; row += 32) {
        float y = (float(group.y * 64 + row) - 4.5) * inverse.y;
        float3 color = 0;
        [unroll]
        for (uint j = 0; j < 6; ++j) {
            color += inputColor.SampleLevel(linearClamp, float2(taps[j].x, y), 0).rgb * (taps[j].y / sum);
        }
        horizontal[row][local.x] = color;
    }
    GroupMemoryBarrierWithGroupSync();
    if (any(pixel >= dst)) {
        return;
    }
    // %223..615。纵向十二个样本，未启用 alpha 卷积时第四通道重复 R。
    float weights[12];
    sum = 0;
    [unroll]
    for (uint j = 0; j < 12; ++j) {
        weights[j] = gaussianWeight(start.y + j - center.y);
        sum += weights[j];
    }
    float3 color = 0;
    [unroll]
    for (uint j = 0; j < 12; ++j) {
        color += horizontal[2 * local.y + j][local.x] * (weights[j] / sum);
    }
    nextLevel[pixel] = float4(color, color.r);
}

[[vk::binding(3, 0)]] Texture2D<float4> distortionField;
[[vk::binding(4, 0)]] cbuffer GaussianView {
    float materialView : packoffset(c96.x);
};

// 4bf89e81 %1..10。全屏三角形的 Z 和 W 均为一。
float4 gaussianVertex(uint index : SV_VertexID, out float2 uv : TEXCOORD0) : SV_Position {
    uv = float2((index << 1) & 2, index & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 1, 1);
}

// 140cb6e..b86、140d3bb..3dd，组 132 变体 1，7cf14e55 %7..19。
float4 resolveGaussian(float2 uv : TEXCOORD0) : SV_Target0 {
    uint width, height;
    inputColor.GetDimensions(width, height);
    float blur = distortionField.Sample(linearClamp, uv).b;
    float level = max(0, log2(1 + blur * blur * (float(height >> 3) * 1.78)));
    return float4(inputColor.SampleLevel(linearClamp, uv, materialView == 0 ? level : 0).rgb, 1);
}

[[vk::binding(5, 0)]] Texture2D<float4> coarserBloom;
[[vk::binding(6, 0)]] cbuffer BloomLevel {
    float3 coefficient;
    float pyramidLevel;
};

// 6115b83..6115bb1 将首个采样器的上下限固定在同一层。组 673 的 292ff09f %8..39。
float4 blendBloom(float2 uv : TEXCOORD0) : SV_Target0 {
    float3 color = inputColor.SampleLevel(linearClamp, uv, pyramidLevel).rgb * coefficient;
    return float4(color + coarserBloom.Sample(linearClamp, uv).rgb, 1);
}
