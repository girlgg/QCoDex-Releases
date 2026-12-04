// Source-qualified local MFP with capacity for four native layers. The provider supplies every native
// record/image; this entry owns fourth-layer sampling and the shared evaluator
// retains all original material, weight, transport and final-light operations.
qcm_LocalLayerInput local_fourth_layer_input(Surface s) {
    qcm_LocalLayerInput layer = (qcm_LocalLayerInput)0;
    if (params.layer_count < 4u) { return layer; }
    layer.words=params.l3_words; layer.r86=params.l3_r86; layer.r87=params.l3_r87;
    layer.r88=params.l3_r88; layer.r89=params.l3_r89; layer.r90=params.l3_r90; layer.r93=params.l3_r93;
    layer.declared=true; layer.sample_valid=true;
    layer.color=float4(1.0,1.0,1.0,1.0); layer.normal=float4(0.0,0.5,1.0,0.5);
    layer.tint_mask=float4(1.0,1.0,1.0,1.0); layer.mask=1.0;
    // Native eager gate precedes execution and uses the primary source UV.
    layer.gate=sample_l3_gate(s.uv).r; layer.gate_resident=engine_l3_gate_is_resident();
    if ((layer.words.y & 0x1000u) == 0u) { return layer; }
    uint flags=layer.words.x;
    qcm_F323Uv uv=qcm_local_layer_uv(layer.words, layer.r89, s, 3u, s.uv);
    layer.sample_valid=uv.valid;
    if ((flags & 128u) != 0u) {
        layer.color=sample_l3_color(uv.value); layer.sample_valid=layer.sample_valid&&engine_l3_color_is_resident();
        if ((flags & 4096u) != 0u) {
            layer.tint_mask=sample_l3_tint_mask(uv.value); layer.sample_valid=layer.sample_valid&&engine_l3_tint_mask_is_resident();
        }
    }
    if ((flags & 256u) != 0u && ((flags >> 2u) & 3u) != 3u && (flags & 0x0e000000u) != 0u) {
        layer.normal=sample_l3_normal(uv.value); layer.sample_valid=layer.sample_valid&&engine_l3_normal_is_resident();
    }
    if ((flags & 1024u) != 0u) {
        layer.mask=sample_l3_mask(uv.value).r; layer.sample_valid=layer.sample_valid&&engine_l3_mask_is_resident();
    }
    if ((flags & 2048u) != 0u) {
        layer.height = sample_l3_height(uv.value).r;
        layer.sample_valid = layer.sample_valid && engine_l3_height_is_resident();
    }
    if ((flags & 0x20000u) != 0u && (flags & 0x1000000u) == 0u && (layer.r86.z & 0xff000000u) != 0u) {
        layer.side=sample_l3_side(uv.value); layer.sample_valid=layer.sample_valid&&engine_l3_side_is_resident();
    }
    if ((flags & 0x10000u) != 0u && (layer.r86.z & 0x00ff0000u) != 0u) {
        layer.mfp=sample_l3_mfp(uv.value); layer.mfp_resident=engine_l3_mfp_is_resident();
    }
    return layer;
}

SurfaceLitAttributes evaluate_material(Surface s) {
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
    qcm_LocalLayerInput fourth=local_fourth_layer_input(s);
    SurfaceLitAttributes a = qcm_local_layers_evaluate_declared(s,params.layer_count,false,float3(0.0,0.0,0.0),
        true,samples,resident,false,true,fourth,(qcm_LocalLayerHeight)0);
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
