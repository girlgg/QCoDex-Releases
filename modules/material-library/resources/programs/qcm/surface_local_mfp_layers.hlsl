// Current MP44fec source-local material and explicit workbench screen policy.
// Original scene/instance/weather overlays are outside this authored request;
// the provider qualifies that request and the complete enabled source inputs.
SurfaceLitAttributes evaluate_material(Surface s) {
    uint4 words[3] = {params.l0_words,params.l1_words,params.l2_words};
    uint4 r86[3] = {params.l0_r86,params.l1_r86,params.l2_r86};
    uint4 r89[3] = {params.l0_r89,params.l1_r89,params.l2_r89};
    float4 samples[3] = {float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3] = {false,false,false};
    for (uint k = 0u; k < min(params.layer_count,3u); ++k) {
        if ((words[k].y & 0x1000u) == 0u || (words[k].x & 0x10000u) == 0u
            || (r86[k].z & 0x00ff0000u) == 0u) { continue; }
        qcm_F323Uv uv = qcm_local_layer_uv(words[k], r89[k], s, k, qcm_map_layer_source_uv(s,words[k],k,0u));
        if (k == 0u) { samples[k] = sample_l0_mfp(uv.value); resident[k] = engine_l0_mfp_is_resident(); }
        else if (k == 1u) { samples[k] = sample_l1_mfp(uv.value); resident[k] = engine_l1_mfp_is_resident(); }
        else { samples[k] = sample_l2_mfp(uv.value); resident[k] = engine_l2_mfp_is_resident(); }
    }
    uint evaluated_layers = params.layer_count;
    bool trailing_layers_valid = true;
    if (params.layer_count == 5u) {
        // Both trailing native records skip the fold after their eager primary-UV gate read.
        float fourth_gate = sample_l3_gate(s.uv).r;
        float fifth_gate = sample_l4_gate(s.uv).r;
        trailing_layers_valid = engine_l3_gate_is_resident() && engine_l4_gate_is_resident()
            && qcm_f323_finite(fourth_gate) && qcm_f323_finite(fifth_gate);
        evaluated_layers = 3u;
    }
    qcm_LocalLayerHeight height = (qcm_LocalLayerHeight)0;
    if (evaluated_layers == 3u && (words[1].x & 2048u) != 0u && (words[1].y & 0x1040u) == 0x1040u) {
        // PS44FECA %1148..1178 and %1388..1404: R101 transforms the separate source UV.
        // Its Z selects inversion before the rational fold using the original R97.w.
        float2 height_uv = qcm_map_layer_split_height_uv(s.uv_layers[1], s.uv, words[1], params.l1_r90);
        float sampled_height = sample_l1_height(height_uv).r;
        height.multiply = (words[1].y & 0x8000u) != 0u;
        height.value = !height.multiply && params.l1_r90.z != 0u ? 1.0 - sampled_height : sampled_height;
        height.used = true;
        height.valid = engine_l1_height_is_resident() && qcm_f323_finite2(height_uv) && qcm_f323_finite(height.value);
    }
    bool fold_sampled_thickness = params.layer_count == 2u && (params.source_sample_policy & 2u) != 0u;
    SurfaceLitAttributes a = qcm_local_layers_evaluate_declared(s, evaluated_layers, fold_sampled_thickness,
        float3(0.0,0.0,0.0), true, samples, resident, false, (params.source_sample_policy & 256u) != 0u,
        (qcm_LocalLayerInput)0, height, true);
    a.material_valid = a.material_valid && trailing_layers_valid && params.preview_mfp_phase_policy == 1u;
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
