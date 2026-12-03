// Own PS298b/d2f56/preb001 bounded reference entry, no whole donor gate.
// Count1/2/3 stay true; generic attributes/lighting are explicit approximations.
// All derivatives precede sample-dependent guards. Default inactive slots do
// not imply source fields existed; own groups dispatch only declared ordinals.
SurfaceLitAttributes evaluate_material(Surface s) {
    precise float2 uv0 = s.uv;
    if (params.layer_count>0.0 && qcm_map_layer_active(params.constant_registers[85])) {uv0=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[85]),params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],float2(f16tof32((params.constant_registers[95].x) & 65535u), f16tof32((params.constant_registers[95].x) >> 16u)).x);}
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);
    precise float2 uv1 = s.uv;
    if (params.layer_count>1.0 && qcm_map_layer_active(params.constant_registers[96])) {uv1=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[96]),params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],float2(f16tof32((params.constant_registers[106].x) & 65535u), f16tof32((params.constant_registers[106].x) >> 16u)).x);}
    precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 uv2 = s.uv;
    if (params.layer_count>2.0 && qcm_map_layer_active(params.constant_registers[107])) {uv2=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[107]),params.constant_registers[107],params.constant_registers[108],params.constant_registers[111],float2(f16tof32((params.constant_registers[117].x) & 65535u), f16tof32((params.constant_registers[117].x) >> 16u)).x);}
    precise float2 dx2 = ddx(uv2);precise float2 dy2 = ddy(uv2);
    precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
    if (params.source_mode!=0u || params.face_policy!=1u || params.weight_uses_vertex_color!=1u || params.coverage_kind!=0u || params.thin_back_enabled!=0u || params.mfp_back_lobe_enabled!=0u || params.reference_decal_policy!=1u || params.reference_weather_policy!=1u || params.reference_frame_policy!=1u || (params.layer_count!=1.0&&params.layer_count!=2.0&&params.layer_count!=3.0)||!qcm_map_layer_active(params.constant_registers[85])||!qcm_298b_finite3(s.world_position)||!qcm_298b_finite3(s.world_normal)||!qcm_298b_finite3(s.view_dir)) {return qcm_298b_invalid(s);}
    qcm_298b_state accumulator = qcm_298b_zero();
    if (params.layer_count>0.0&&qcm_map_layer_active(params.constant_registers[85])) {
        precise float gate = sample_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color=sample_l0_color_grad(uv0,dx0,dy0);}
        if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint=sample_l0_tint_grad(uv0,dx0,dy0);}
        if ((params.constant_registers[85].x&475136u)!=0u) {sampled_side=sample_l0_side_grad(uv0,dx0,dy0);}
        precise float4 sampled_normal = sample_l0_normal_grad(uv0,dx0,dy0);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_local(local,params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[93]);
        // Original base gate*literalCOLOR0 remains, and blend cumulative
        // baseweight is its independent literal1. No laterheight_weight call.
        precise float weight = gate;precise float edge = -1.0;
        if (qcm_map_layer_bit(params.constant_registers[85].x,11u)) {
            precise float2 height_uv = uv0;precise float2 height_dx = dx0;precise float2 height_dy = dy0;
            if (qcm_map_layer_bit(params.constant_registers[85].x,6u)) {height_uv=s.uv;height_dx=primary_dx;height_dy=primary_dy;}
            precise float height = sample_l0_height_grad(height_uv,height_dx,height_dy).r;
            qcm_298b_edge bounded_edge = qcm_298b_base_edge(height,params.constant_registers[91]);
            if (!bounded_edge.valid) {return qcm_298b_invalid(s);}
            edge=bounded_edge.value;
        }
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (true) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[85],0u,weight,edge);}
    }
    if (params.layer_count>1.0&&qcm_map_layer_active(params.constant_registers[96])) {
        precise float gate = sample_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color=sample_l1_color_grad(uv1,dx1,dy1);}
        if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint=sample_l1_tint_grad(uv1,dx1,dy1);}
        if ((params.constant_registers[96].x&475136u)!=0u) {sampled_side=sample_l1_side_grad(uv1,dx1,dy1);}
        precise float4 sampled_normal = sample_l1_normal_grad(uv1,dx1,dy1);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_local(local,params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[104]);
        // Own later bit11clear, weights[1,R,G,B] and complete state recurrence.
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate,1.0,1.0,params.constant_registers[97].w,1u);precise float edge = -1.0;
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[96],1u,weight,edge);}
    }
    if (params.layer_count>2.0&&qcm_map_layer_active(params.constant_registers[107])) {
        precise float gate = sample_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color=sample_l2_color_grad(uv2,dx2,dy2);}
        if (qcm_map_layer_bit(params.constant_registers[107].x,12u)) {tint=sample_l2_tint_grad(uv2,dx2,dy2);}
        if ((params.constant_registers[107].x&475136u)!=0u) {sampled_side=sample_l2_side_grad(uv2,dx2,dy2);}
        precise float4 sampled_normal = sample_l2_normal_grad(uv2,dx2,dy2);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_local(local,params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[115]);
        // Own later bit11clear, weights[1,R,G,B] and complete state recurrence.
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,gate,1.0,1.0,params.constant_registers[108].w,1u);precise float edge = -1.0;
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[107],2u,weight,edge);}
    }
    if (!qcm_298b_state_finite(accumulator)) {return qcm_298b_invalid(s);}
    return qcm_298b_attributes(s,accumulator);
}