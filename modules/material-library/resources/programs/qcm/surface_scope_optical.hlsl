// Native MRT source contract: required frame/vertex/sampler inputs begin missing.
// Source-owned attachment initialization is required before pass planning.
// Existing material vertex/instance streams carry raw Q and original per-draw
// frame values; no uniform substitutes an original varying.
struct ScopeOpticalVertexInput {
    [[vk::location(3)]] float4 texcoords : TEXCOORD0;
    [[vk::location(19)]] float4 raw_q : TEXCOORD1;
    [[vk::location(20)]] float4 native_position : TEXCOORD2;
    [[vk::location(27)]] float4 native_instance_q : TEXCOORD3;
    [[vk::location(28)]] float4 native_scale_extent : TEXCOORD4;
    [[vk::location(29)]] float4 native_decode_center : TEXCOORD5;
    [[vk::location(30)]] float4 native_translation_u24 : TEXCOORD6;
};
struct ScopeOpticalVertexOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] sample float2 primary_uv : TEXCOORD0;
    [[vk::location(1)]] linear float2 relief_uv : TEXCOORD1;
};
ScopeOpticalVertexOutput scope_optical_vertex(ScopeOpticalVertexInput input) {
    uint packed_q = uint(input.raw_q.x) | (uint(input.raw_q.y) << 16u);
    uint3 translation_bits = qcm_scope_unpack_translation(input.native_translation_u24);
    float3 decode_center = input.native_decode_center.xyz;
    precise float3 local_position;
    if (input.native_position.w == 1.0) {
        local_position = input.native_position.xyz;
    } else {
        local_position = qcm_scope_native_local_position(uint3(input.native_position.xyz),
            decode_center, input.native_scale_extent.w, false, ((float3)(0.0)));
    }
    precise float3 relative_position = qcm_scope_native_relative_position(local_position,
        input.native_scale_extent.xyz, input.native_instance_q, translation_bits,
        params.native_origin_bits);
    ScopeOpticalVertexOutput output = (ScopeOpticalVertexOutput)0;
    output.position = qcm_scope_native_clip_position(relative_position,
        params.native_view0, params.native_view1, params.native_view2, params.native_view3);
    output.primary_uv = input.texcoords.xy;
    output.relief_uv = qcm_scope_vertex_eye_relief_uv(packed_q, input.texcoords.xy,
        input.native_scale_extent.xyz, input.native_instance_q,
        params.native_view0.xyz, params.native_view1.xyz, params.native_scene365);
    return output;
}
// Surface inspection cannot recover the original varying. Only the dedicated
// vertex/fragment pair below owns that interpolation and native MRT contract.
SurfaceScopeOpticalAttributes evaluate_material(Surface s) {
    return (SurfaceScopeOpticalAttributes)0;
}
qcm_ScopeOpticalMrt scope_optical_native_mrt(ScopeOpticalVertexOutput input) {
    if (params.native_frame_ready != 1u || params.native_vertex_ready != 1u) { discard; }
    precise float3 primary = sample_primary(input.primary_uv).rgb;
    precise float3 relief = sample_relief(input.relief_uv).rgb;
    precise float red = 0.0;
    if ((params.scene26_x & 3u) != 0u && (params.scene26_x & 12u) == 4u) {
        if (params.native_screen_mask_ready != 1u) { discard; }
        precise float2 uv = qcm_scope_screen_uv(input.position.xy, params.view8_x, params.view7_zw);
        red = sample_screen_mask_level(uv, 0.0).r;
    }
    qcm_ScopeOpticalMrt mrt = qcm_scope_optical_produce(params.scene398_y,
        params.scene359_rgb, params.scene26_x, params.scene27_y, params.scene361_x,
        params.scene466_x, primary, relief, red);
    if (mrt.discarded) { discard; }
    return mrt;
}
EngineFragmentOutput scope_optical_fragment(ScopeOpticalVertexOutput input) {
    // MRT output is not an ordinary RGB surface or a BSDF.
    discard;
    return (EngineFragmentOutput)0;
}
float4 scope_optical_wire(ScopeOpticalVertexOutput input) : SV_Target0 {
    discard;
    return ((float4)(0.0));
}

struct ScopeOpticalAccumulationOutput {
    float4 color : SV_Target0;
    float3 auxiliary : SV_Target1;
    float3 chroma : SV_Target2;
};
ScopeOpticalAccumulationOutput scope_optical_accumulation(ScopeOpticalVertexOutput input) {
    qcm_ScopeOpticalMrt mrt = scope_optical_native_mrt(input);
    ScopeOpticalAccumulationOutput output;
    output.color = mrt.color;
    output.auxiliary = mrt.auxiliary;
    // In scalar mode the original Target2 is undef and its consumer is disabled.
    // This storage value is not evidence of a native zero initialization.
    output.chroma = mrt.chroma_written ? mrt.chroma : ((float3)(0.0));
    return output;
}
