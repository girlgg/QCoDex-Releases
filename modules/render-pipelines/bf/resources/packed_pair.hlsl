// 4ce80ebc %21..70。t33.a 直接给出标量，t32.b 为独立属性，程序不读材质常量。
BfGBuffer packedPairGBuffer(BfTintVertex input) {
    float4 base = colorMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float3 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias).xyz;
    float2 xy = packed.xy * 2 - 1;
    float3 local = float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
    float3 normal = normalize(mul(float3x3(input.rowX, input.rowY, input.rowZ), local));
    return bfPairedMaps(input.world, normal, saturate(base.rgb), saturate(base.a), saturate(packed.z), 0.5);
}
