struct GBufferOutput {
    float4 normal_roughness:SV_Target0;float4 diffuse_occlusion:SV_Target1;
    float4 reflectance:SV_Target2;float4 emission_highlight:SV_Target3;
    float2 depth_valid:SV_Target4;uint4 surface_id:SV_Target5;uint coverage:SV_Coverage;
};
GBufferOutput fs_gbuffer(VertexOutput input,bool front:SV_IsFrontFace
#ifdef QCODEX_FRAGMENT_IDENTITY
    ,uint primitive_index:SV_PrimitiveID
#endif
){
    Surface s=engine_surface(input,front);MaterialAttributes attributes=evaluate_material(s);
    if(!engine_deferred_compatible(s,attributes))discard;
    float opacity=engine_opacity(attributes);uint coverage=0xffffffffu;
    if(params.engine_alpha_cutoff>=0){coverage=engine_coverage(opacity,ddx(opacity),ddy(opacity),params.engine_alpha_cutoff);if(coverage==0)discard;}
    MaterialSurfaceResponse a=engine_response(s,attributes);GBufferOutput output;
    output.normal_roughness=float4(normalize(a.normal),a.roughness);output.diffuse_occlusion=float4(a.diffuse,a.occlusion);
    output.reflectance=float4(a.f0,float(a.model));output.emission_highlight=float4(a.emission,float(draw.state.x));
    output.depth_valid=float2(input.clip_position.z,1);output.surface_id=engine_material_visibility();
#ifdef QCODEX_FRAGMENT_IDENTITY
    output.surface_id=engine_fragment_visibility(input.instance_index,primitive_index);
#endif
    output.coverage=coverage;return output;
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
