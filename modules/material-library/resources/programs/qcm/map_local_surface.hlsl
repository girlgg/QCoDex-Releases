// Original NoScreen local/side fold. Native scene diffusion, weather and
// overlay remain unprovided. Current file selectors drive the same operations.
SurfaceLitAttributes evaluate_material(Surface s){
    qcm_map_layer accumulator=(qcm_map_layer)0;SurfaceLitSide side=surface_lit_side_defaults();
    if(params.layer_count>0.5&&qcm_map_layer_active(params.l0_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l0_words,0u,params.source_mode),params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,sample_l0_color(uv),sample_l0_normal(uv),sample_l0_tint_mask(uv),float4(0,0,0,0));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l0_words,s.normal_transforms[0],0u,params.source_mode);
        SurfaceLitSide current_side=qcm_map_layer_side_local(local.rgb,params.l0_words,params.l0_r86,params.l0_r87,params.l0_r90,params.l0_r93,sample_l0_side(uv),params.source_mode);
        accumulator=current;side=current_side;
    }
    if(params.layer_count>1.5&&qcm_map_layer_active(params.l1_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l1_words,1u,params.source_mode),params.l1_uv,params.l1_words,params.l1_r86,params.l1_r89,params.l1_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,sample_l1_color(uv),sample_l1_normal(uv),sample_l1_tint_mask(uv),float4(0,0,0,0));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l1_words,s.normal_transforms[0],1u,params.source_mode);
        SurfaceLitSide current_side=qcm_map_layer_side_local(local.rgb,params.l1_words,params.l1_r86,params.l1_r87,params.l1_r90,params.l1_r93,sample_l1_side(uv),params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l1_words.x,1u,sample_l1_gate(s.uv).r,sample_l1_mask(uv).r,sample_l1_height(uv).r,params.l1_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l1_words.x,weight);side=qcm_map_layer_side_blend(side,current_side,params.l1_words,weight,params.source_mode);}
    }
    if(params.layer_count>2.5&&qcm_map_layer_active(params.l2_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l2_words,2u,params.source_mode),params.l2_uv,params.l2_words,params.l2_r86,params.l2_r89,params.l2_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,sample_l2_color(uv),sample_l2_normal(uv),sample_l2_tint_mask(uv),float4(0,0,0,0));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l2_words,s.normal_transforms[0],2u,params.source_mode);
        SurfaceLitSide current_side=qcm_map_layer_side_local(local.rgb,params.l2_words,params.l2_r86,params.l2_r87,params.l2_r90,params.l2_r93,sample_l2_side(uv),params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l2_words.x,2u,sample_l2_gate(s.uv).r,sample_l2_mask(uv).r,sample_l2_height(uv).r,params.l2_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l2_words.x,weight);side=qcm_map_layer_side_blend(side,current_side,params.l2_words,weight,params.source_mode);}
    }
    if(params.layer_count>3.5&&qcm_map_layer_active(params.l3_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l3_words,3u,params.source_mode),params.l3_uv,params.l3_words,params.l3_r86,params.l3_r89,params.l3_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l3_words,params.l3_r86,params.l3_r87,params.l3_r88,params.l3_r89,sample_l3_color(uv),sample_l3_normal(uv),sample_l3_tint_mask(uv),float4(0,0,0,0));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l3_words,s.normal_transforms[0],3u,params.source_mode);
        SurfaceLitSide current_side=qcm_map_layer_side_local(local.rgb,params.l3_words,params.l3_r86,params.l3_r87,params.l3_r90,params.l3_r93,sample_l3_side(uv),params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l3_words.x,3u,sample_l3_gate(s.uv).r,sample_l3_mask(uv).r,sample_l3_height(uv).r,params.l3_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l3_words.x,weight);side=qcm_map_layer_side_blend(side,current_side,params.l3_words,weight,params.source_mode);}
    }
    return qcm_map_layer_surface_output(s,accumulator,params.prefix_words,params.face_policy,float3(0,0,0),side);
}

// Independent, source-bound prepass. Kind0 is opaque; kind2 retains the old
// reconstructed-primitive/no-noise preview floor, not native exception proof.
// Kind3 keeps direct R*actual source Alpha and does not use the cubic curve.
uint evaluate_coverage(Surface s){
    if(params.coverage_kind==0u)return 0xffffffffu;
    float2 uv=qcm_map_layer_static_uv(s.uv_layers[0],params.l0_uv,params.l0_words);
    float2 dx=ddx_fine(uv)*params.coverage_derivative_scale,dy=ddy_fine(uv)*params.coverage_derivative_scale;
    float width=1.0;
    if(params.coverage_kind==2u){float2 kdx=dx*params.coverage_width,kdy=dy*params.coverage_width;width=max(sqrt(max(dot(kdx,kdx),dot(kdy,kdy))),0.000001);}
    uint selector=(params.l0_words.x>>4u)&7u;float scalar=selector==5u?1.0:s.color.x;
    uint count=max(frame.light_count.z,1u),mask=0u;
    for(uint i=0u;i<min(count,4u);++i){
        float2 offset=engine_sample_offset(count,i);
        float value=sample_l0_coverage_mask(uv+offset.x*dx+offset.y*dy).r,coverage=value;
        if(params.coverage_kind==2u){float q=saturate((width-0.0625+0.125*value)/(2.0*width));coverage=saturate((q*q)*(3.0-2.0*q));}
        if(coverage*scalar>0.5019608139991751)mask|=1u<<i;
    }return mask;
}
