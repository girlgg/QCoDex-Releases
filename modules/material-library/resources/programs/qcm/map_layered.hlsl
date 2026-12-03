// Original PS93 first120/stride204 local loop. Provider gates retain its
// supported file/time0 UV, weights and independent F0 secondary publication.
// Lighting/decals/lightmaps/runtime overrides remain authored preview inputs.
float3 map_layer_mfp_backlight(qcm_map_layer local,uint4 words,uint4 r86,uint4 r87,float4 side_sample){
    float3 diffuse=qcm_map_material_diffuse(local);
    float3 mfp=qcm_map_material_mfp(diffuse,words,r86,params.prefix_words,side_sample,qcm_map_layer_bit(words.x,16u));
    return qcm_map_direct_burley(diffuse,mfp,words,r87,side_sample);
}
float3 map_layer_native_mfp(qcm_map_layer local,uint4 words,uint4 r86,float4 side_sample){
    return qcm_map_material_mfp(qcm_map_material_diffuse(local),words,r86,params.prefix_words,side_sample,true);
}
SurfaceLitSide map_layer_later_side(SurfaceLitSide side,uint4 words,float weight){
    side.presence=qcm_map_layer_side_presence(side.presence,words,weight,params.source_mode);return side;
}
SurfaceLitAttributes evaluate_material(Surface s){
    qcm_map_layer accumulator=(qcm_map_layer)0;SurfaceLitSide side=surface_lit_side_defaults();
    float3 thin_back=0.0,direct_back=0.0;float4 mfp_back_lobe=0.0;
    // The active base assigns directly; no invented base weight/gate/mask.
    if(qcm_map_layer_active(params.l0_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l0_words,0u,params.source_mode),params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
        qcm_map_layer current=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,sample_l0_color(uv),sample_l0_normal(uv),sample_l0_tint_mask(uv),sample_l0_emissive(uv));
        accumulator=qcm_map_layer_source_frame(current,params.l0_words,s.normal_transforms[0],0u,params.source_mode);
        if(params.thin_back_enabled==1u)thin_back=qcm_map_ready_backlight(params.l0_words,params.l0_r87,sample_l0_thin(uv).rgb,sample_l0_side(uv));
        else if(params.thin_back_enabled==2u)direct_back=map_layer_mfp_backlight(current,params.l0_words,params.l0_r86,params.l0_r87,sample_l0_side(uv));
        if(params.mfp_back_lobe_enabled==1u)mfp_back_lobe=float4(map_layer_native_mfp(current,params.l0_words,params.l0_r86,sample_l0_side(uv)),1.0);
        if((params.l0_words.x&0x60000u)!=0u)side=qcm_map_layer_side_local(current.rgb,params.l0_words,params.l0_r86,params.l0_r87,params.l0_r90,params.l0_r93,sample_l0_side(uv),params.source_mode);
        if(params.source_mode==0u)side.presence=qcm_map_layer_bit(params.l0_words.y,17u)?1.0:0.0;
    }
    if(params.layer_count>1.5&&qcm_map_layer_active(params.l1_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l1_words,1u,params.source_mode),params.l1_uv,params.l1_words,params.l1_r86,params.l1_r89,params.l1_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,sample_l1_color(uv),sample_l1_normal(uv),sample_l1_tint_mask(uv),sample_l1_emissive(uv));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l1_words,s.normal_transforms[0],1u,params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l1_words.x,1u,sample_l1_gate(s.uv).r,sample_l1_mask(uv).r,sample_l1_height(uv).r,params.l1_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l1_words.x,weight);side=map_layer_later_side(side,params.l1_words,weight);}
    }
    if(params.layer_count>2.5&&qcm_map_layer_active(params.l2_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l2_words,2u,params.source_mode),params.l2_uv,params.l2_words,params.l2_r86,params.l2_r89,params.l2_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l2_words,params.l2_r86,params.l2_r87,params.l2_r88,params.l2_r89,sample_l2_color(uv),sample_l2_normal(uv),sample_l2_tint_mask(uv),sample_l2_emissive(uv));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l2_words,s.normal_transforms[0],2u,params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l2_words.x,2u,sample_l2_gate(s.uv).r,sample_l2_mask(uv).r,sample_l2_height(uv).r,params.l2_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l2_words.x,weight);side=map_layer_later_side(side,params.l2_words,weight);}
    }
    if(params.layer_count>3.5&&qcm_map_layer_active(params.l3_words)){
        float2 uv=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l3_words,3u,params.source_mode),params.l3_uv,params.l3_words,params.l3_r86,params.l3_r89,params.l3_atlas_phase);
        qcm_map_layer local=qcm_map_layer_local(params.l3_words,params.l3_r86,params.l3_r87,params.l3_r88,params.l3_r89,sample_l3_color(uv),sample_l3_normal(uv),sample_l3_tint_mask(uv),sample_l3_emissive(uv));
        qcm_map_layer current=qcm_map_layer_source_frame(local,params.l3_words,s.normal_transforms[0],3u,params.source_mode);
        float weight=qcm_map_layer_weight(s.color,params.l3_words.x,3u,sample_l3_gate(s.uv).r,sample_l3_mask(uv).r,sample_l3_height(uv).r,params.l3_r86.w,params.weight_uses_vertex_color);
        if(weight>=0.003921568859368563){accumulator=qcm_map_layer_blend(accumulator,current,params.l3_words.x,weight);side=map_layer_later_side(side,params.l3_words,weight);}
    }
    SurfaceLitAttributes result=qcm_map_layer_surface_transport_output(s,accumulator,params.prefix_words,params.face_policy,thin_back,mfp_back_lobe,side);
    result.direct_back_transmission=direct_back;return result;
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
    float scalar=1.0;uint selector=(params.l0_words.x>>4u)&7u;
    if(params.coverage_kind==3u)scalar=s.color.x;
    else switch(selector){case 0u:case 4u:scalar=s.color.x;break;case 1u:scalar=s.color.y;break;case 2u:scalar=s.color.z;break;case 3u:scalar=s.color.w;break;default:break;}
    uint count=max(frame.light_count.z,1u),mask=0u;
    for(uint i=0u;i<min(count,4u);++i){
        float2 offset=engine_sample_offset(count,i);
        float value=sample_l0_coverage_mask(uv+offset.x*dx+offset.y*dy).r,coverage=value;
        if(params.coverage_kind==2u){float q=saturate((width-0.0625+0.125*value)/(2.0*width));coverage=saturate((q*q)*(3.0-2.0*q));}
        if(coverage*scalar>0.5019608139991751)mask|=1u<<i;
    }return mask;
}
