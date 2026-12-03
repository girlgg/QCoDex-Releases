// Original f1fc full-resolution per-sample_index math only, not native route observation.
struct EyelashResolveOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};
EyelashResolveOutput EyelashResolveOutput_make(float4 source, float4 attenuation) { EyelashResolveOutput result_struct = {source, attenuation}; return result_struct; }
float4 vs_resolve(uint index : SV_VertexID) : SV_Position {
    static const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[index], 0.0, 1.0);
}
EyelashResolveOutput fs_resolve(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    if (resolve_params.isolated_zero_h_ready != 1.0 || resolve_params.chroma_enabled != 0.0 ||
        resolve_params.normalize_chroma != 0.0 ||
        resolve_params.vbt_configuration_ready != 1.0 ||
        (resolve_params.vbt_flags & (20u | 32u | 192u)) != 0u ||
        !qcm_vbt_dense_configuration(64u, resolve_params.vbt_flags)) { discard; }
    int2 pixel = ((int2)(position.xy));
    precise float3 s = accumulation_target_0.Load(pixel, int(sample_index)).rgb;
    precise float3 r = accumulation_target_1.Load(pixel, int(sample_index)).rgb;
    // Renderer zero-clears the physical H attachment; c1 has no location2 output.
    // This group admits no other producer. Chroma remains forcibly unenabled.
    precise float3 h = accumulation_target_2.Load(pixel, int(sample_index)).rgb;
    qcm_OitResolve result = qcm_oit_resolve(s, r, h, false, false);
    return EyelashResolveOutput_make(float4(result.source, 1.0),
        float4(((float3)(1.0)) - result.transmittance, 1.0));
}