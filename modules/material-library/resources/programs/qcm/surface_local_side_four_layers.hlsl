// The ordinary four-layer source adds only authored normal, AO and gloss in its fourth layer.
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.layer_count != 4u) {
        const bool product_order_gloss = params.layer_count == 2u && (params.source_sample_policy & 256u) != 0u;
        return qcm_local_layers_evaluate(s, false, 0.0, product_order_gloss);
    }

    qcm_LocalLayerInput fourth = (qcm_LocalLayerInput)0;
    fourth.words = params.l3_words;
    fourth.r86 = params.l3_r86;
    fourth.r87 = params.l3_r87;
    fourth.r88 = params.l3_r88;
    fourth.r89 = params.l3_r89;
    fourth.r90 = params.l3_r90;
    fourth.r93 = params.l3_r93;
    fourth.declared = true;
    fourth.color = 1.0;
    fourth.tint_mask = 1.0;
    fourth.mask = 1.0;

    fourth.gate = sample_l3_gate(s.uv).r;
    fourth.gate_resident = engine_l3_gate_is_resident();
    qcm_F323Uv uv = qcm_local_layer_uv(fourth.words, fourth.r89, s, 3u, s.uv);
    fourth.normal = sample_l3_normal(uv.value);
    fourth.sample_valid = uv.valid && engine_l3_normal_is_resident();

    const float4 no_mfp = float4(0.0, 0.0, 0.0, 0.0);
    float4 mfp_samples[3] = {no_mfp, no_mfp, no_mfp};
    bool mfp_resident[3] = {false, false, false};
    return qcm_local_layers_evaluate_declared(s, params.layer_count, false, 0.0,
        false, mfp_samples, mfp_resident, false, true, fourth, (qcm_LocalLayerHeight)0);
}
