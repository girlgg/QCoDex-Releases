// PS 27a5394d。寄存器按签名保留，Vulkan 描述符与采样器分开。
[[vk::binding(1, 1)]] Texture2D<float4> colorMap;
[[vk::binding(3, 1)]] Texture2D<float4> normalMap;
[[vk::binding(5, 1)]] Texture2D<float4> rippleMap;
[[vk::binding(4, 1)]] SamplerState normalSampler;
[[vk::binding(2, 1)]] SamplerState colorSampler;

BfGBuffer clothGBuffer(float4 dynamics : TEXCOORD0, float3 world : TEXCOORD1,
    float2 uv : TEXCOORD2, float3 rowX : TEXCOORD3, float3 rowY : TEXCOORD4,
    float3 rowZ : TEXCOORD5, bool front : SV_IsFrontFace) {
    float4 surface = asfloat(params.surface_words[0]);
    float2 rippleScale = surface.xy;
    float scalarScale = surface.z;
    float rippleStrength = surface.w;
    float phaseScale = asfloat(params.surface_words[1].x);
    float4 color = colorMap.SampleBias(colorSampler, uv, mipBias);
    float scalar = saturate(color.a * scalarScale);
    float2 xy = normalMap.SampleBias(normalSampler, uv, mipBias).xy * 2 - 1;
    float z = sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x));
    float2 rippleUV = uv * float2(1, 0.4) * rippleScale - dynamics.z - dynamics.x * 0.45 * phaseScale;
    float2 ripple = rippleMap.SampleBias(colorSampler, rippleUV, mipBias).xy * 2 - 1;
    float attenuation = saturate((1 - saturate(2 * dynamics.w)) * 0.8 + 0.2);
    float gain = saturate((dynamics.y - 0.15) * 1.2);
    float weight = gain * gain * attenuation * saturate(uv.x) * rippleStrength;
    float3 local = float3(xy + weight * ripple, z);
    float3 mapped = mul(float3x3(rowX, rowY, rowZ), local);
    float3 normal = normalize(front ? mapped : -mapped);
    float cosine = saturate(dot(normalize(normal), normalize(eye - world)));
    float complement = 1 - scalar;
    float exponent = exp2(-1 - complement * complement * 16);
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(saturate(color.rgb), saturate(exp2(log2(1 + cosine) * exponent)));
    result.attributes = float4(0.874509871006012, 0.5, 0.5, 0.8823529481887817);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, 65280), 255, 0);
    return result;
}
