// b90ce0d2 的 t0 比速度程序多一个标量，位置为半精度，t10 选择部件可见位。
BfLayeredVertex vehicleTint(BfVertex input) {
    return bfLayeredVertex(input, true, 72, false);
}

struct BfVehicleTintParameters {
    uint4 surface_words[4];
    uint4 lighting_words[5];
    uint4 collection_words[33];
    uint4 instance_words[1];
    float3 tint_color;
    uint draw_flags;
    float emission_scale;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfVehicleTintParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

BfGBuffer vehicleTintGBuffer(BfLayeredVertex v) {
    // 90649bf1 %24..84，偏移由 cb1[3].z 提供。
    float4 controls = asfloat(params.surface_words[3]);
    float4 source = colorMap.SampleBias(surfaceSampler, v.uv.xy, controls.z);
    float3 packed = normalMap.SampleBias(surfaceSampler, v.uv.xy, controls.z).xyz;
    float scalar = bfProjectedCurve(asfloat(params.surface_words[0]), source.a);
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 mapped = mul(basis, bfProjectedNormal(packed.xy));
    float3 color = source.rgb;
    // %85..154，实例值仅在条件开启时参与。倾角使用几何法线。
    if (params.surface_words[2].w != 0) {
        float4 tint = asfloat(params.surface_words[1]);
        float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
        color = lerp(color * tint.rgb, asfloat(params.collection_words[11].yzw), axis.y * tint.w);
        if (asfloat(instanceRecords.Load(72 * (firstInstance + v.instanceIndex))) > 0.2) {
            float3 low = float3(0.056236621, 0.0512773395, 0.0512773395);
            low += (source.a > 0.28 ? 0 : 0.5) * float3(0.21334669, 0.250041306, 0.327486455);
            color = lerp(low, color, saturate(source.a * 3.02777815 - 0.791944504));
        }
    }
    BfGBuffer result = bfProjectedOutput(mapped, normalize(eye - v.world), float4(color,scalar), 0.5, 0, 1, 1);
    if (params.surface_words[3].x != 0) {
        // %269..303，平方前钳制通道，之后继续乘原始通道。
        float3 value = asfloat(params.surface_words[2].xyz) * saturate(packed.z);
        result.radiance.rgb = value * value * (controls.y * packed.z) *
            asfloat(params.lighting_words[4].y) * characterLight.w;
    }
    return result;
}
