// Primary World local folds keep every layer on the original UV0.
// Entry/output scope belongs to the program; the packet supplies operands.
// requires: qcm_map_primary_surface
qcm_map_layer qcm_map_primary_fold(Surface s,bool auxiliary){
    qcm_map_layer accumulator=(qcm_map_layer)0;
    bool base_entry=auxiliary?qcm_map_auxiliary_colour(params.l0_words):qcm_map_nonzero_control_words(params.l0_words);
    if(params.primary_layer_count>0u&&base_entry)accumulator=qcm_map_primary_local(s,true).local;
    bool entry1=auxiliary?qcm_map_auxiliary_colour(params.l1_words):qcm_map_nonzero_control_words(params.l1_words);
    if(params.primary_layer_count>1u&&entry1){
        float2 uv=qcm_map_layer_uv(s.uv_layers[0],params.l1_uv,params.l1_words,params.l1_r86,params.l1_r89,params.l1_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l1_words.x,7u))color=sample_l1_color(uv);
        if(qcm_map_layer_bit(params.l1_words.x,8u))normal=sample_l1_normal(uv);
        if(qcm_map_layer_bit(params.l1_words.x,12u))tint=sample_l1_tint_mask(uv);
        if(qcm_map_layer_bit(params.l1_words.x,9u))emission=sample_l1_emissive(uv);
        qcm_map_layer current=qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,color,normal,tint,emission);
        float gate=sample_l1_gate(s.uv_layers[0]).r,height=1.0,mask=1.0;
        if(qcm_map_layer_bit(params.l1_words.x,11u))height=sample_l1_height(uv).r;
        if(qcm_map_layer_bit(params.l1_words.x,10u))mask=sample_l1_mask(uv).r;
        float weight=qcm_map_layer_weight_fold(gate,params.l1_words.x,mask,height,params.l1_r86.w);
        // Keep implicit local samples before this varying gate.
        if(weight>=0.003921568859368563)accumulator=qcm_map_layer_blend(accumulator,current,params.l1_words.x,weight);
    }
    bool entry2=auxiliary?qcm_map_auxiliary_colour(params.l2_words):qcm_map_nonzero_control_words(params.l2_words);
    if(params.primary_layer_count>2u&&entry2){
        float2 uv=qcm_map_layer_uv(s.uv_layers[0],params.l2_uv,params.l2_words,params.l2_r86,params.l2_r89,params.l2_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l2_words.x,7u))color=sample_l2_color(uv);
        if(qcm_map_layer_bit(params.l2_words.x,8u))normal=sample_l2_normal(uv);
        if(qcm_map_layer_bit(params.l2_words.x,12u))tint=sample_l2_tint_mask(uv);
        if(qcm_map_layer_bit(params.l2_words.x,9u))emission=sample_l2_emissive(uv);
        qcm_map_layer current=qcm_map_layer_local(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,color,normal,tint,emission);
        float gate=sample_l2_gate(s.uv_layers[0]).r,height=1.0,mask=1.0;
        if(qcm_map_layer_bit(params.l2_words.x,11u))height=sample_l2_height(uv).r;
        if(qcm_map_layer_bit(params.l2_words.x,10u))mask=sample_l2_mask(uv).r;
        float weight=qcm_map_layer_weight_fold(gate,params.l2_words.x,mask,height,params.l2_r86.w);
        // Keep implicit local samples before this varying gate.
        if(weight>=0.003921568859368563)accumulator=qcm_map_layer_blend(accumulator,current,params.l2_words.x,weight);
    }
    bool entry3=auxiliary?qcm_map_auxiliary_colour(params.l3_words):qcm_map_nonzero_control_words(params.l3_words);
    if(params.primary_layer_count>3u&&entry3){
        float2 uv=qcm_map_layer_uv(s.uv_layers[0],params.l3_uv,params.l3_words,params.l3_r86,params.l3_r89,params.l3_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l3_words.x,7u))color=sample_l3_color(uv);
        if(qcm_map_layer_bit(params.l3_words.x,8u))normal=sample_l3_normal(uv);
        if(qcm_map_layer_bit(params.l3_words.x,12u))tint=sample_l3_tint_mask(uv);
        if(qcm_map_layer_bit(params.l3_words.x,9u))emission=sample_l3_emissive(uv);
        qcm_map_layer current=qcm_map_layer_local(params.l3_words,params.l3_r86,params.l3_r87,params.l3_r88,params.l3_r89,color,normal,tint,emission);
        float gate=sample_l3_gate(s.uv_layers[0]).r,height=1.0,mask=1.0;
        if(qcm_map_layer_bit(params.l3_words.x,11u))height=sample_l3_height(uv).r;
        if(qcm_map_layer_bit(params.l3_words.x,10u))mask=sample_l3_mask(uv).r;
        float weight=qcm_map_layer_weight_fold(gate,params.l3_words.x,mask,height,params.l3_r86.w);
        // Keep implicit local samples before this varying gate.
        if(weight>=0.003921568859368563)accumulator=qcm_map_layer_blend(accumulator,current,params.l3_words.x,weight);
    }
    return accumulator;
}
