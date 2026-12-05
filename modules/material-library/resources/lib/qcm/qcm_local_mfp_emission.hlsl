// requires: qcm_local_layers, qcm_mfp_surface
// Source-qualified first-layer MFP/emission; coverage belongs to the source policy.
// Own6c7 and FB94 use this numeric path without sampled alpha thickness.
SurfaceLitAttributes qcm_evaluate_local_mfp_emission(Surface s, qcm_LocalLayerEmissions layer_emission_inputs,
    float atlas_phase = 0.0) {
    SurfaceLitAttributes a=surface_lit_defaults(s);
    a.material_valid=false;
    const bool product_order_gloss = (params.source_sample_policy & 256u) != 0u;
    const bool layered = product_order_gloss && (params.layer_count == 2u ||
        (params.layer_count == 3u && layer_emission_inputs.third_active));
    if (!engine_source_record_validated() || (params.layer_count != 1u && !layered)
        || (params.l0_words.y & 0x1000u) == 0u) { return a; }
    qcm_F323Uv uv=qcm_local_layer_uv(params.l0_words, params.l0_r89, s, 0u, s.uv);
    if (!uv.valid) { return a; }
    if ((params.source_sample_policy & 32768u) != 0u) {
        if (!qcm_f323_finite(atlas_phase)) {
            return a;
        }
        uv.value = qcm_map_layer_atlas_uv(uv.value, params.l0_r86, atlas_phase);
    }
    qcm_LocalUnitEmission emission={float3(0.0,0.0,0.0),uv.valid};
    if ((params.l0_words.x & 512u) != 0u) {
        float3 emission_sample=sample_l0_emission(uv.value).rgb;
        emission=qcm_local_unit_emission(params.l0_words.x,params.l0_r87.y,
            params.emissive_bit20_scale,params.emissive_scale,emission_sample,uv.valid,
            engine_l0_emission_is_resident());
    }
    float4 mfp[3]={float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0),float4(0.0,0.0,0.0,0.0)};
    bool resident[3]={false,false,false};
    if ((params.l0_words.x & 0x10000u) != 0u && (params.l0_r86.z & 0x00ff0000u) != 0u) {
        mfp[0]=sample_l0_mfp(uv.value);
        resident[0]=engine_l0_mfp_is_resident();
    }
    a = qcm_local_layers_evaluate_declared(s, params.layer_count, false, emission.value, true, mfp, resident,
        false, product_order_gloss, (qcm_LocalLayerInput)0, (qcm_LocalLayerHeight)0, false, layer_emission_inputs, uv);
    a.material_valid = a.material_valid && emission.valid && params.preview_mfp_phase_policy == 1u;
    return a;
}
