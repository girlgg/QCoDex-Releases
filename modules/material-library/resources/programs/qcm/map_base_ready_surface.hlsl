// Base encoded Ready plus ordinary local fold; scene/MFP/full MRT are
// independent outputs. Geometry keeps the inspected primary F0 preview ABI.
SurfaceLitAttributes evaluate_material(Surface s){
    qcm_map_layer accumulator=(qcm_map_layer)0;SurfaceLitSide side=surface_lit_side_defaults();float3 thin_back=0.0;
    if(qcm_map_layer_active(params.l0_words)){
        float2 uv=qcm_map_layer_uv(s.uv,params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l0_words.x,7u))color=sample_l0_color(uv);
        if(qcm_map_layer_bit(params.l0_words.x,8u))normal=sample_l0_normal(uv);
        if(qcm_map_layer_bit(params.l0_words.x,12u))tint=sample_l0_tint_mask(uv);
        if(qcm_map_layer_bit(params.l0_words.x,9u))emission=sample_l0_emissive(uv);
        qcm_map_layer current=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color,normal,tint,emission);
        accumulator=qcm_map_layer_source_frame(current,params.l0_words,s.normal_transforms[0],0u,0u);
        if(qcm_map_layer_bit(params.l0_words.x,13u)){
            float4 thickness=0.0;if(qcm_map_layer_bit(params.l0_words.x,14u))thickness=sample_l0_side(uv);
            thin_back=qcm_map_ready_backlight(params.l0_words,params.l0_r87,sample_l0_thin(uv).rgb,thickness);
        }side.presence=qcm_map_layer_bit(params.l0_words.y,17u)?1.0:0.0;
    }
    if(params.layer_count>1.5&&qcm_map_layer_active(params.l1_words)){
        float2 uv=qcm_map_layer_uv(s.uv,params.l1_uv,params.l1_words,params.l1_r86,params.l1_r89,params.l1_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l1_words.x,7u))color=sample_l1_color(uv);
        if(qcm_map_layer_bit(params.l1_words.x,8u))normal=sample_l1_normal(uv);
        if(qcm_map_layer_bit(params.l1_words.x,12u))tint=sample_l1_tint_mask(uv);
        if(qcm_map_layer_bit(params.l1_words.x,9u))emission=sample_l1_emissive(uv);
        qcm_map_layer local=qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,color,normal,tint,emission);
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l1_words,s.normal_transforms[0],1u,0u);
        float mask=1.0,height=0.0;
        if(qcm_map_layer_bit(params.l1_words.x,10u))mask=sample_l1_mask(uv).r;
        if(qcm_map_layer_bit(params.l1_words.x,11u))height=sample_l1_height(uv).r;
        float weight=qcm_map_layer_weight(s.color,params.l1_words.x,1u,sample_l1_gate(s.uv).r,mask,height,params.l1_r86.w,1u);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l1_words.x,weight);side.presence=qcm_map_layer_side_presence(side.presence,params.l1_words,weight,0u);}
    }
    return qcm_map_layer_surface_output(s,accumulator,params.prefix_words,1u,thin_back,side);
}
