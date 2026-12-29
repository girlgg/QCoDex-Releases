// 530a854a、88ac7ea8。独立 80 字节实例与 48 字节材质，UV 对应 t5。
[[vk::binding(0, 1)]] cbuffer BfFacePart {
    uint4 surface_words[3];
    uint4 instance_words[5];
    uint draw_flags;
};
[[vk::binding(2, 1)]] SamplerState faceSampler;
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(3, 1)]] Texture2D<float4> tex33;
[[vk::binding(5, 1)]] Texture2D<float4> tex34;

BfFaceTargets facePartGBuffer(BfFaceVertex v) {
    float4 source = tex34.SampleBias(faceSampler, v.uv.xy, mipBias);
    float3 response = tex32.SampleBias(faceSampler, v.uv.xy, mipBias).rgb;
    float3 nmt = tex33.SampleBias(faceSampler, v.uv.xy, mipBias).rgb;
    float2 xy = 2 * nmt.xy - 1;
    float3 normal = normalize(mul(float3x3(v.rowX, v.rowY, v.rowZ),
        float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)))));
    float4 c0 = asfloat(surface_words[0]);
    float4 c1 = asfloat(surface_words[1]);
    float3 color = lerp(c1.rgb * source.rgb, source.rgb, response.b);
    if (surface_words[2].y != 0) {
        color = lerp(color, c0.rgb, response.b);
    }
    float2 factors = asfloat(instanceRecords.Load2(v.address));
    float radius = (64 + 31 * saturate(factors.y * response.r)) / 255;
    float transmission = saturate(1 - asfloat(instanceRecords.Load(v.address + 76)) * response.g);
    uint3 spec = uint3(saturate(float3(c0.w, c1.w, source.a + asfloat(surface_words[2].x))) * 255 + 0.5);
    return bfFaceSurface(normal, saturate(source.a), color * factors.x, saturate(nmt.b),
        normalize(eye - v.world), float3(radius, transmission, 0.2), normal, spec.z, spec.x | (spec.y << 8), 255);
}
