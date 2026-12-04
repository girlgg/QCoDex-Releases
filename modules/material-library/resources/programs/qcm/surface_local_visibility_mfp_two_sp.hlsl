// Exact SP551 two-layer source-local MFP and source-qualified fresh visibility.
// Original scene/instance/weather overlays are outside this authored request;
// the provider qualifies that request and the complete enabled source inputs.
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes invalid = surface_lit_defaults(s);
    invalid.material_valid = false;
    if (!engine_source_record_validated() || params.layer_count != 2u
        || params.preview_mfp_phase_policy != 1u || params.source_sample_policy != 68u
        || any(params.prefix != uint4(0x40090u,0x8004826u,0x90001fc0u,3u))) { return invalid; }
    uint4 words[3] = {params.l0_words,params.l1_words,params.l2_words};
    uint4 r86[3] = {params.l0_r86,params.l1_r86,params.l2_r86};
    uint4 r89[3] = {params.l0_r89,params.l1_r89,params.l2_r89};
    float4 samples[3] = {float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3] = {false,false,false};
    for (uint k = 0u; k < min(params.layer_count,3u); ++k) {
        if ((words[k].y & 0x1000u) == 0u || (words[k].x & 0x10000u) == 0u
            || (r86[k].z & 0x00ff0000u) == 0u) { continue; }
        qcm_F323Uv uv = qcm_local_layer_uv(words[k], r89[k], s, k, s.uv);
        if (k == 0u) { samples[k] = sample_l0_mfp(uv.value); resident[k] = engine_l0_mfp_is_resident(); }
        else if (k == 1u) { samples[k] = sample_l1_mfp(uv.value); resident[k] = engine_l1_mfp_is_resident(); }
        else { samples[k] = sample_l2_mfp(uv.value); resident[k] = engine_l2_mfp_is_resident(); }
    }
    SurfaceLitAttributes a = qcm_local_layers_evaluate_screen(s,samples,resident);
    a.material_valid = a.material_valid && params.preview_mfp_phase_policy == 1u;
    return a;
}

// The actual material evaluator above owns the native local fields.
[earlydepthstencil]
qcm_MfpMrtOutput fs_mfp_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    if (!engine_visible_fragment(int2(input.clip_position.xy),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    return qcm_mfp_surface_mrt(s,evaluate_material(s));
}
