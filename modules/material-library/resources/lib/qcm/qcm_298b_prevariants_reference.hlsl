// Complete value records and forward-used function declarations.
struct qcm_298b_prevariants_coverage {uint mask;float minimum;bool packed_alpha_flag;};
qcm_298b_state qcm_298b_prevariants_local(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r93, float4 side_sample);
qcm_298b_prevariants_coverage qcm_298b_prevariants_coverage_make(uint mask, float minimum, bool packed_alpha_flag);
qcm_298b_prevariants_coverage qcm_298b_prevariants_pre_coverage(float4 a, float width, float variant);
SurfaceLitAttributes qcm_298b_prevariants_attributes(Surface s, qcm_298b_state a, float frame_factor);
// requires: qcm_298b_reference
// Genuine pass/output differences remain in the consuming program.
// Native MFP inlet L2138..2148. The reusable local cut supplies other channels;
// override its old-domain zero here, before native blend, using actual T78.
qcm_298b_state qcm_298b_prevariants_local(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, uint4 r93, float4 side_sample) {
    qcm_298b_state result_value = qcm_298b_local(local,words,r86,r87,r93);
    if (qcm_map_layer_bit(words.x,16u)) {
        precise float factor = float((r86.z>>16u)&255u)*0.007843137718737125;
        precise float3 mfp = side_sample.rgb*factor;
        result_value.MFP_r=mfp.r;result_value.MFP_g=mfp.g;result_value.MFP_b=mfp.b;
    }
    return result_value;
}

qcm_298b_prevariants_coverage qcm_298b_prevariants_coverage_make(uint mask, float minimum, bool packed_alpha_flag) { qcm_298b_prevariants_coverage result_struct = {mask, minimum, packed_alpha_flag}; return result_struct; }
qcm_298b_prevariants_coverage qcm_298b_prevariants_pre_coverage(float4 a, float width, float variant) {
    // Own pre COLOR %57 is literal1 for all fifteen C8(21/22)clear classes.
    // Reference t35 disabled: all thresholds retain native float 128/255.
    // Four sample positions/frame width leaves are finite reference inputs.
    uint mask = 0u;precise float minimum = 1.0;
    for(uint k = 0u;k<4u;k++){
        precise float sample_value = a[k];precise float value = sample_value;
        if (variant==1.0) {
            // 28975 L469..479 ordered derivative-width polynomial.
            precise float scaled = sample_value*0.125;
            precise float numerator = (width-0.0625)+scaled;
            precise float normalized = saturate(numerator/(width*2.0));
            value=saturate((normalized*normalized)*(3.0-normalized*2.0));
        }else{
            // 1ca630 L456..458 direct threshold and independent min Phi.
            minimum=min(sample_value,minimum);
        }
        if (value>0.501960813999176) {mask=mask|(1u<<k);}
    }
    return qcm_298b_prevariants_coverage_make(mask,minimum,minimum<0.9960784316062927);
}
SurfaceLitAttributes qcm_298b_prevariants_attributes(Surface s, qcm_298b_state a, float frame_factor) {
    precise float3 rgb = float3(a.Cd_r, a.Cd_g, a.Cd_b);
    precise float2 xy = float2(a.normal_x, a.normal_y);
    precise float z = 1.0-0.6000000238418579*dot(xy,xy);
    precise float3 normal = qcm_map_layer_world_normal(s,xy,z,1u,params.constant_registers[8]);
    // Reuse only the admitted numeric post F0 cut; C8bit17clear bypasses MFP
    // normalization. Own constructor carries actual MFP through the output.
    precise float metal = saturate(a.F0-0.10000000149011612)*1.1111111640930176;
    precise float3 original_f0 = saturate(metal*rgb+((float3)(min(a.F0,0.10000000149011612))));
    SurfaceLitSide side = SurfaceLitSide_make(float3(a.latent_side_r, a.latent_side_g, a.latent_side_b),
        a.side_shape,a.side_amount,a.execution_presence,a.retro,true);
    precise float3 mfp = float3(a.MFP_r, a.MFP_g, a.MFP_b);
    // Approximate finite destination: existing preview direct-back RGB consumer.
    // Native MFP mode/frame/light transfer and native frame alpha destinations
    // are unknown. Keep their known local RGB and alpha affine consumers live.
    return SurfaceLitAttributes_make(rgb,a.F0,a.roughness,normal,true,a.AO*frame_factor,
        float3(a.E_r, a.E_g, a.E_b),1.0,((float3)(0.0)),1.0,
        ((float3)(0.0)),((float3)(0.0)),mfp,((float4)(0.0)),
        float4(original_f0, 1.0),side);
}