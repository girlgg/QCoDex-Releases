// ce38fe55。横向先读场景，纵向再读横向输出。未覆盖位置沿用场景颜色。
[[vk::binding(0, 0)]] Texture2D<float> cameraDepth;
[[vk::binding(1, 0)]] Texture2D<float2> blurMask;
[[vk::binding(2, 0)]] Texture2D<float4> inputColor;
[[vk::binding(3, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> outputColor;
[[vk::binding(4, 0)]] cbuffer BfBlur {
    float2 dimensions : packoffset(c22.x);
    float3 blurProjection : packoffset(c94.x);
    float materialView : packoffset(c96.x);
};

void bfCustomBlur(uint2 pixel, float2 axis) {
    if (any(pixel >= uint2(dimensions))) {
        return;
    }
    float2 mask = blurMask.Load(int3(pixel, 0));
    float4 color = inputColor.Load(int3(pixel, 0));
    if (mask.x != 0 && materialView == 0) {
        // %23..38。投影的 Z 常量、斜率和半视场角正切由当前视图提供。
        float depth = cameraDepth.Load(int3(pixel, 0));
        float distance = blurProjection.x / (depth - blurProjection.y);
        float radius = mask.x * mask.y / (distance * blurProjection.z);
        float2 uv = (float2(pixel) + 0.5) / dimensions;
        static const float offsets[10] = {-2, -1.28, -0.72, -0.32, -0.08, 0.08, 0.32, 0.72, 1.28, 2};
        [unroll]
        for (uint i = 0; i < 10; ++i) {
            float2 location = (uv + 0.5 * axis * radius * offsets[i]) * dimensions;
            if (all(location >= 0) && all(location < dimensions)) {
                color.rgb += inputColor.Load(int3(location, 0)).rgb;
            }
        }
        // %88..90 原始位型 0x3fb74538e0000000。
        color.rgb *= 0.0909;
    }
    outputColor[pixel] = color;
}

[numthreads(8, 8, 1)]
void blurX(uint3 id : SV_DispatchThreadID) {
    bfCustomBlur(id.xy, float2(1, 0));
}

[numthreads(8, 8, 1)]
void blurY(uint3 id : SV_DispatchThreadID) {
    bfCustomBlur(id.xy, float2(0, 1));
}
