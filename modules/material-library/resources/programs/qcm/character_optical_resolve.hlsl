// Sample-wise original f1fc resolve. The material library owns its formula.
// The manifest generates accumulation_target_0/1/2 and ResolveParams.

struct qcm_OitResolveOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};

float4 vs_resolve(uint index : SV_VertexID) : SV_Position {
    static const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[index], 0.0, 1.0);
}

qcm_OitResolveOutput fs_resolve(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    int2 pixel = ((int2)(position.xy));
    precise float3 color = accumulation_target_0.Load(pixel, int(sample_index)).rgb;
    precise float3 auxiliary = accumulation_target_1.Load(pixel, int(sample_index)).rgb;
    precise float3 chroma = accumulation_target_2.Load(pixel, int(sample_index)).rgb;
    // Scalar writers publish literal zero chroma; both enabled operations are
    // exact identities on that input. RGB writers share the same real group.
    qcm_OitResolve resolved = qcm_oit_resolve(color, auxiliary, chroma, true, true);
    qcm_OitResolveOutput output = (qcm_OitResolveOutput)0;
    output.source = float4(resolved.source, 1.0);
    output.attenuation = float4(((float3)(1.0)) - resolved.transmittance, 1.0);
    return output;
}
