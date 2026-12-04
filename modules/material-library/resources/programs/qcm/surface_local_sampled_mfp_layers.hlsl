// Own 746/5120 dual-layer sampled thickness and real MFP screen publication.
SurfaceLitAttributes evaluate_material(Surface s) {
    float4 samples[3] = {float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3] = {false,false,false};
    if ((params.l0_words.y & 0x1000u) != 0u && (params.l0_words.x & 0x10000u) != 0u
        && (params.l0_r86.z & 0x00ff0000u) != 0u) {
        qcm_F323Uv uv = qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
        samples[0] = sample_l0_mfp(uv.value);
        resident[0] = engine_l0_mfp_is_resident();
    }
    // Independent booleans retain both the original direct thickness consumer
    // and the actual MFP publication. No old programme/default is changed.
    SurfaceLitAttributes a = qcm_local_layers_evaluate_inputs(s,true,float3(0.0,0.0,0.0),
        true,samples,resident,false);
    a.material_valid = a.material_valid && params.preview_mfp_phase_policy == 1u;
    return a;
}

[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
