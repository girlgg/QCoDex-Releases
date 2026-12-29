[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

// 70c47c89 与 4ce80ebc 共用五目标编码。属性目标的 G、B 分量由各自程序给出。
BfGBuffer bfPairedMaps(float3 world, float3 normal, float3 color, float scalar, float attribute, float coefficient) {
    float facing = saturate(dot(normalize(normal), normalize(eye - world)));
    float exponent = exp2(-1 - (1 - scalar) * (1 - scalar) * 16);
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(color, saturate(exp2(log2(facing + 1) * exponent)));
    result.attributes = float4(0, attribute, coefficient, 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, 65280), 255, 0);
    return result;
}
