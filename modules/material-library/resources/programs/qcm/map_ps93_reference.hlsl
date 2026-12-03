// Original PS93 first120/stride204 count1..3 single-output projection.
// Every required native field remains a host obligation even where this
// projection eliminates edge/MFP carriers. Scene/light writers stay preview.
SurfaceLitAttributes qcm93_reference_invalid(Surface s){SurfaceLitAttributes a=surface_lit_defaults(s);a.albedo=float3(1,0,1);return a;}
SurfaceLitAttributes evaluate_material(Surface s){
    if((params.layer_count!=1.0&&params.layer_count!=2.0&&params.layer_count!=3.0)||!qcm_map_layer_active(params.constant_registers[85]))return qcm93_reference_invalid(s);
    float2 uv0=qcm_map_layer_uv(s.uv,params.l0_uv,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    float4 tint0=1.0,color0=1.0,normal0=0.0;
    if(qcm_map_layer_bit(params.constant_registers[85].x,12u))tint0=sample_l0_tint(uv0);
    if(qcm_map_layer_bit(params.constant_registers[85].x,7u))color0=sample_l0_color(uv0);
    if(qcm_map_layer_bit(params.constant_registers[85].x,8u))normal0=sample_l0_normal(uv0);
    qcm_map_layer local0=qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color0,normal0,tint0,float4(0,0,0,0));
    qcm_map_layer accumulator=qcm_map_layer_source_frame(local0,params.constant_registers[85],s.normal_transforms[0],0u,0u);
    float presence=qcm_map_layer_bit(params.constant_registers[85].y,17u)?1.0:0.0;
    if(params.layer_count>=2.0&&qcm_map_layer_active(params.constant_registers[96])){
        float gate1=sample_l1_gate(s.uv).r;
        float weight1=qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate1,1.0,1.0,params.constant_registers[97].w,1u);
        if(weight1>=0.003921568859368563){
            float2 uv1=qcm_map_layer_uv(s.uv,params.l1_uv,params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
            float4 tint1=1.0,color1=1.0,normal1=0.0;
            if(qcm_map_layer_bit(params.constant_registers[96].x,12u))tint1=sample_l1_tint(uv1);
            if(qcm_map_layer_bit(params.constant_registers[96].x,7u))color1=sample_l1_color(uv1);
            if(qcm_map_layer_bit(params.constant_registers[96].x,8u))normal1=sample_l1_normal(uv1);
            qcm_map_layer local1=qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color1,normal1,tint1,float4(0,0,0,0));
            qcm_map_layer current1=qcm_map_layer_source_frame(local1,params.constant_registers[96],s.normal_transforms[0],1u,0u);
            presence=qcm_map_layer_side_presence(presence,params.constant_registers[96],weight1,0u);accumulator=qcm_map_layer_blend(accumulator,current1,params.constant_registers[96].x,weight1);
        }
    }
    if(params.layer_count==3.0&&qcm_map_layer_active(params.constant_registers[107])){
        float gate2=sample_l2_gate(s.uv).r;
        float weight2=qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,gate2,1.0,1.0,params.constant_registers[108].w,1u);
        if(weight2>=0.003921568859368563){
            float2 uv2=qcm_map_layer_uv(s.uv,params.l2_uv,params.constant_registers[107],params.constant_registers[108],params.constant_registers[111],params.l2_atlas_phase);
            float4 tint2=1.0,color2=1.0,normal2=0.0;
            if(qcm_map_layer_bit(params.constant_registers[107].x,12u))tint2=sample_l2_tint(uv2);
            if(qcm_map_layer_bit(params.constant_registers[107].x,7u))color2=sample_l2_color(uv2);
            if(qcm_map_layer_bit(params.constant_registers[107].x,8u))normal2=sample_l2_normal(uv2);
            qcm_map_layer local2=qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],color2,normal2,tint2,float4(0,0,0,0));
            qcm_map_layer current2=qcm_map_layer_source_frame(local2,params.constant_registers[107],s.normal_transforms[0],2u,0u);
            presence=qcm_map_layer_side_presence(presence,params.constant_registers[107],weight2,0u);accumulator=qcm_map_layer_blend(accumulator,current2,params.constant_registers[107].x,weight2);
        }
    }
    return qcm_ps93_reference_attributes(s,accumulator,presence,params.constant_registers[8]);
}
