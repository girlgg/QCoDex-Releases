// Material-owned consumer of the exact float post-MRT SSS result. MS4 samples
// remain independent until the existing dual-source HDR composition finishes.
struct F323MediumResolveOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};
F323MediumResolveOutput F323MediumResolveOutput_make(float4 source, float4 attenuation) { F323MediumResolveOutput result_struct = {source, attenuation}; return result_struct; }
float4 vs_f323_medium_resolve(uint index : SV_VertexID) : SV_Position {
    precise float2 first_two = select(index == 1u, float2(3.0, -1.0), float2(-1.0, -1.0));
    precise float2 position = select(index == 2u, float2(-1.0, 3.0), first_two);
    return float4(position, 0.0, 1.0);
}
F323MediumResolveOutput fs_f323_medium_resolve(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    uint2 pixel = ((uint2)(position.xy));
    uint2 grid = (pixel << ((uint2)(1u))) + uint2(sample_index & 1u, sample_index >> 1u);
    precise float4 source = engine_preparation_f323_medium_resolved.Load(int3(((int2)(grid)), 0));
    // Original covered and diagnostic results replace this HDR sample with
    // source.a=1/attenuation=1; uncovered exact KEEP has both vectors zero.
    return F323MediumResolveOutput_make(source, ((float4)(source.a)));
}