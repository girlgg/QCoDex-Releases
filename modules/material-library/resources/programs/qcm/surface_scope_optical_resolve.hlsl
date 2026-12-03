// Provider-owned external frame inputs; bindings are declared by the manifest.
// They must reference actual native sources. No preparation image is fabricated.
[[vk::binding(0, 3)]] Texture2D<float4> scope_native_depth;
[[vk::binding(1, 3)]] Texture2DMS<float4> scope_native_alternate_color;
[[vk::binding(2, 3)]] Texture2DMS<float4> scope_native_alternate_auxiliary;
[[vk::binding(3, 3)]] SamplerState scope_native_depth_sampler;
struct ScopeOpticalResolveOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};
struct ScopeOpticalResolveVertexInput {
    [[vk::location(0)]] float3 position : POSITION0;
};
float4 vs_resolve(ScopeOpticalResolveVertexInput input) : SV_Position {
    return qcm_scope_native_clip_position(input.position,
        resolve_params.resolve_view0, resolve_params.resolve_view1,
        resolve_params.resolve_view2, resolve_params.resolve_view3);
}
ScopeOpticalResolveOutput fs_resolve(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    if (resolve_params.native_resolve_ready != 1u) { discard; }
    qcm_ScopeResolveFrame native_frame;
    native_frame.scene468_y = resolve_params.scene468_y;
    native_frame.scene466_x = resolve_params.scene466_x;
    native_frame.scene475 = resolve_params.scene475;
    native_frame.scene476 = resolve_params.scene476;
    native_frame.scene478 = resolve_params.scene478;
    native_frame.scene479 = resolve_params.scene479;
    native_frame.scene481_w = resolve_params.scene481_w;
    native_frame.scene86 = resolve_params.scene86;
    native_frame.scene37_y = resolve_params.scene37_y;
    qcm_OitResolve result = qcm_scope_optical_resolve(uint2(position.xy), sample_index,
        native_frame, accumulation_target_0, accumulation_target_1, accumulation_target_2,
        scope_native_depth, scope_native_alternate_color, scope_native_alternate_auxiliary,
        scope_native_depth_sampler);
    ScopeOpticalResolveOutput output;
    output.source = float4(result.source, 1.0);
    output.attenuation = float4(((float3)(1.0)) - result.transmittance, 1.0);
    return output;
}
