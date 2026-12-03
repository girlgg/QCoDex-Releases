// Original ordinal World input, with explicit final Ready/MFP consumers.
SurfaceLitAttributes evaluate_material(Surface s){
    bool angular_basis = params.angular_layer_basis != 0u;
    bool continuous_weight = params.continuous_layer_weight != 0u;
    bool direct = angular_basis && !qcm_map_layer_bit(params.prefix_words.y, 22u);
    uint4 controls[4]={params.l0_words,params.l1_words,params.l2_words,uint4(0u,0u,0u,0u)};
    qcm_map_transport_plan plan=qcm_map_ready_back_plan(controls,params.layer_count,params.prefix_words,direct);
    qcm_map_world_transport_surface value=(qcm_map_world_transport_surface)0;
    if(params.layer_count>0u&&qcm_map_nonzero_control_words(params.l0_words)){
        float2 uv=s.uv_layers[0]*params.l0_uv.xy+params.l0_uv.zw;
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0,ready=0.0,transport=0.0;
        if(qcm_map_layer_bit(params.l0_words.x,7u))color=sample_l0_color(uv);
        if(qcm_map_layer_bit(params.l0_words.x,8u))normal=sample_l0_normal(uv);
        if(qcm_map_layer_bit(params.l0_words.x,12u))tint=sample_l0_tint_mask(uv);
        if(plan.layers[0].ready)ready=sample_l0_thin(uv);
        if(plan.layers[0].thickness||plan.layers[0].mfp)transport=sample_l0_side(uv);
        if(qcm_map_layer_bit(params.l0_words.x,9u))emission=sample_l0_emissive(uv);
        qcm_map_layer local=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color,normal,tint,emission);
        qcm_map_transport_value extra=qcm_map_world_local_transport(params.l0_words,params.l0_r86,params.l0_r87,params.prefix_words,direct,plan.layers[0],ready,transport);
        value=qcm_map_world_transport_make(local,extra);
    }
    if(params.layer_count>1u&&qcm_map_nonzero_control_words(params.l1_words)){
        float2 uv=s.uv_layers[1]*params.l1_uv.xy+params.l1_uv.zw;
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0,ready=0.0,transport=0.0;
        if(qcm_map_layer_bit(params.l1_words.x,7u))color=sample_l1_color(uv);
        if(qcm_map_layer_bit(params.l1_words.x,8u))normal=sample_l1_normal(uv);
        if(qcm_map_layer_bit(params.l1_words.x,12u))tint=sample_l1_tint_mask(uv);
        if(plan.layers[1].ready)ready=sample_l1_thin(uv);
        if(plan.layers[1].thickness||plan.layers[1].mfp)transport=sample_l1_side(uv);
        qcm_map_layer local=qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,color,normal,tint,emission);
        qcm_map_transport_value extra=qcm_map_world_local_transport(params.l1_words,params.l1_r86,params.l1_r87,params.prefix_words,direct,plan.layers[1],ready,transport);
        qcm_map_world_transport_surface current=qcm_map_world_transport_make(qcm_map_world_transport_frame(s,local,params.l1_words.x,0u,angular_basis),extra);
        float initial=qcm_map_world_weight(s.color.rgb,3u,params.l1_words.x,1u,sample_l1_gate(float2(0,0)).r),mask=1.0,height=1.0;
        if(qcm_map_layer_bit(params.l1_words.x,10u))mask=sample_l1_mask(uv).r;
        if(qcm_map_layer_bit(params.l1_words.x,11u))height=sample_l1_height(uv).r;
        float weight=qcm_map_layer_weight_fold(initial,params.l1_words.x,mask,height,params.l1_r86.w);
        // Keep implicit gradients before the varying fold gate.
        if (continuous_weight || weight >= 0.003921568859368563) {
            value = qcm_map_world_transport_fold(value, current, params.l1_words.x, weight);
        }
    }
    if(params.layer_count>2u&&qcm_map_nonzero_control_words(params.l2_words)){
        float2 uv=s.uv_layers[2]*params.l2_uv.xy+params.l2_uv.zw;
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0,ready=0.0,transport=0.0;
        if(qcm_map_layer_bit(params.l2_words.x,7u))color=sample_l2_color(uv);
        if(qcm_map_layer_bit(params.l2_words.x,8u))normal=sample_l2_normal(uv);
        if(qcm_map_layer_bit(params.l2_words.x,12u))tint=sample_l2_tint_mask(uv);
        if(plan.layers[2].ready)ready=sample_l2_thin(uv);
        if(plan.layers[2].thickness||plan.layers[2].mfp)transport=sample_l2_side(uv);
        qcm_map_layer local=qcm_map_layer_local(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,color,normal,tint,emission);
        qcm_map_transport_value extra=qcm_map_world_local_transport(params.l2_words,params.l2_r86,params.l2_r87,params.prefix_words,direct,plan.layers[2],ready,transport);
        qcm_map_world_transport_surface current=qcm_map_world_transport_make(qcm_map_world_transport_frame(s,local,params.l2_words.x,1u,angular_basis),extra);
        float initial=qcm_map_world_weight(s.color.rgb,3u,params.l2_words.x,2u,sample_l2_gate(float2(0,0)).r),mask=1.0,height=1.0;
        if(qcm_map_layer_bit(params.l2_words.x,10u))mask=sample_l2_mask(uv).r;
        if(qcm_map_layer_bit(params.l2_words.x,11u))height=sample_l2_height(uv).r;
        float weight=qcm_map_layer_weight_fold(initial,params.l2_words.x,mask,height,params.l2_r86.w);
        // Keep implicit gradients before the varying fold gate.
        if (continuous_weight || weight >= 0.003921568859368563) {
            value = qcm_map_world_transport_fold(value, current, params.l2_words.x, weight);
        }
    }
    return qcm_map_world_ready_surface_output(s, value, params.prefix_words, direct, plan.potential, angular_basis ? 0u : 2u);
}
