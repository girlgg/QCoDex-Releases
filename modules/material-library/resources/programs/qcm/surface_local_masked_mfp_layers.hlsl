// Source-qualified layered MFP and unit-first emission; coverage belongs to the source policy.
// Own6c7 and FB94 use this numeric path without sampled alpha thickness.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a=surface_lit_defaults(s);
    a.material_valid=false;
    if (!engine_source_record_validated() || params.layer_count < 1u || params.layer_count > 3u
        || (params.l0_words.y & 0x1000u) == 0u) { return a; }
    qcm_F323Uv uv=qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
    if (!uv.valid) { return a; }
    qcm_LocalUnitEmission emission={float3(0.0,0.0,0.0),uv.valid};
    if ((params.l0_words.x & 512u) != 0u) {
        float3 emission_sample=sample_l0_emission(uv.value).rgb;
        emission=qcm_local_unit_emission(params.l0_words.x,params.l0_r87.y,
            params.emissive_bit20_scale,params.emissive_scale,emission_sample,uv.valid,
            engine_l0_emission_is_resident());
    }
    float4 mfp[3]={float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3]={false,false,false};
    uint4 words[3]={params.l0_words,params.l1_words,params.l2_words};
    uint4 coefficients[3]={params.l0_r86,params.l1_r86,params.l2_r86};
    uint4 centres[3]={params.l0_r89,params.l1_r89,params.l2_r89};
    for (uint k=0u;k<params.layer_count;++k) {
        if ((words[k].y & 0x1000u)==0u || (words[k].x & 0x10000u)==0u
            || (coefficients[k].z & 0x00ff0000u)==0u) { continue; }
        qcm_F323Uv layer_uv=qcm_local_layer_uv(words[k], centres[k], s, k, s.uv);
        if (k==0u) { mfp[k]=sample_l0_mfp(layer_uv.value); resident[k]=engine_l0_mfp_is_resident(); }
        else if (k==1u) { mfp[k]=sample_l1_mfp(layer_uv.value); resident[k]=engine_l1_mfp_is_resident(); }
        else { mfp[k]=sample_l2_mfp(layer_uv.value); resident[k]=engine_l2_mfp_is_resident(); }
    }
    a=qcm_local_layers_evaluate_inputs(s,false,emission.value,true,mfp,resident,false,
        (params.source_sample_policy & 256u)!=0u);
    a.material_valid=a.material_valid&&emission.valid&&params.preview_mfp_phase_policy==1u;
    return a;
}

[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s=engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
