struct GBufferOutput {
    float4 normal_roughness:SV_Target0;float4 diffuse_occlusion:SV_Target1;
    float4 reflectance:SV_Target2;float4 emission_highlight:SV_Target3;
    float2 depth_valid:SV_Target4;uint4 surface_id:SV_Target5;uint coverage:SV_Coverage;
};
GBufferOutput engine_gbuffer(VertexOutput input, bool front, uint primitive_index, bool write_receiver,
    out float4 receiver_source) {
    Surface s=engine_surface(input,front);MaterialAttributes attributes=evaluate_material(s);
    if(!engine_deferred_compatible(s,attributes))discard;
    float opacity=engine_opacity(attributes);uint coverage=0xffffffffu;
    if(params.engine_alpha_cutoff>=0){coverage=engine_coverage(opacity,ddx(opacity),ddy(opacity),params.engine_alpha_cutoff);if(coverage==0)discard;}
    MaterialSurfaceResponse a=engine_response(s,attributes);GBufferOutput output;
    output.normal_roughness=float4(normalize(a.normal),a.roughness);output.diffuse_occlusion=float4(a.diffuse,a.occlusion);
    output.reflectance=float4(a.f0,float(a.model));output.emission_highlight=float4(a.emission,float(draw.state.x));
    // 深度有效性保留非零约定，接收面入口同时携带原有介电反射率。
    const float depth_valid = write_receiver ? 1.0 + a.receiver_dielectric_f0 : 1.0;
    output.depth_valid = float2(input.clip_position.z, depth_valid);
    output.surface_id = engine_material_visibility();
#ifdef QCODEX_FRAGMENT_IDENTITY
    output.surface_id=engine_fragment_visibility(input.instance_index,primitive_index);
#endif
    receiver_source = float4(a.receiver_source.rgb, a.receiver_source.a - 1.0);
    output.coverage=coverage;return output;
}

GBufferOutput fs_gbuffer(VertexOutput input, bool front : SV_IsFrontFace
#ifdef QCODEX_FRAGMENT_IDENTITY
    , uint primitive_index : SV_PrimitiveID
#endif
) {
#ifndef QCODEX_FRAGMENT_IDENTITY
    const uint primitive_index = 0;
#endif
    float4 receiver_source;
    return engine_gbuffer(input, front, primitive_index, false, receiver_source);
}

struct GBufferReceiverOutput {
    GBufferOutput surface;
    float4 receiver_source : SV_Target6;
};

GBufferReceiverOutput fs_gbuffer_receiver(VertexOutput input, bool front : SV_IsFrontFace
#ifdef QCODEX_FRAGMENT_IDENTITY
    , uint primitive_index : SV_PrimitiveID
#endif
) {
#ifndef QCODEX_FRAGMENT_IDENTITY
    const uint primitive_index = 0;
#endif
    GBufferReceiverOutput output;
    output.surface = engine_gbuffer(input, front, primitive_index, true, output.receiver_source);
    return output;
}

EngineFragmentOutput fs_deferred_residual(VertexOutput input,bool front:SV_IsFrontFace
#ifdef QCODEX_FRAGMENT_IDENTITY
    ,uint primitive_index:SV_PrimitiveID
#endif
){
    Surface s=engine_surface(input,front);MaterialAttributes a=evaluate_material(s);if(engine_deferred_compatible(s,a))discard;
#ifdef QCODEX_FRAGMENT_IDENTITY
    return fs_main(input,front,primitive_index);
#else
    return fs_main(input,front);
#endif
}
