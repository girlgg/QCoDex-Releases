// Own source-coupled PS298b, finite StaticReference lighting projection.
// All derivatives precede sample-dependent guard returns. Dynamic writer,
// native frame/SamplerState/LGV/scene overlay remain explicitly unrecovered.
SurfaceLitAttributes evaluate_material(Surface s) {
    precise float2 uv0 = s.uv;
    if (params.layer_count>0.0 && qcm_map_layer_active(params.constant_registers[85])) {uv0=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.constant_registers[85],0u,0u),qcm_map_layer_transform(params.constant_registers[85]),params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],float2(f16tof32((params.constant_registers[95].x) & 65535u), f16tof32((params.constant_registers[95].x) >> 16u)).x);}
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);
    precise float2 uv1 = s.uv;
    if (params.layer_count>1.0 && qcm_map_layer_active(params.constant_registers[96])) {uv1=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.constant_registers[96],1u,0u),qcm_map_layer_transform(params.constant_registers[96]),params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],float2(f16tof32((params.constant_registers[106].x) & 65535u), f16tof32((params.constant_registers[106].x) >> 16u)).x);}
    precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 uv2 = s.uv;
    if (params.layer_count>2.0 && qcm_map_layer_active(params.constant_registers[107])) {uv2=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.constant_registers[107],2u,0u),qcm_map_layer_transform(params.constant_registers[107]),params.constant_registers[107],params.constant_registers[108],params.constant_registers[111],float2(f16tof32((params.constant_registers[117].x) & 65535u), f16tof32((params.constant_registers[117].x) >> 16u)).x);}
    precise float2 dx2 = ddx(uv2);precise float2 dy2 = ddy(uv2);
    precise float2 uv3 = s.uv;
    if (params.layer_count>3.0 && qcm_map_layer_active(params.constant_registers[118])) {uv3=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.constant_registers[118],3u,0u),qcm_map_layer_transform(params.constant_registers[118]),params.constant_registers[118],params.constant_registers[119],params.constant_registers[122],float2(f16tof32((params.constant_registers[128].x) & 65535u), f16tof32((params.constant_registers[128].x) >> 16u)).x);}
    precise float2 dx3 = ddx(uv3);precise float2 dy3 = ddy(uv3);
    precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
    if (params.source_mode != 0u || params.face_policy != 1u || params.weight_uses_vertex_color != 1u || params.coverage_kind != 0u || params.thin_back_enabled != 0u || params.mfp_back_lobe_enabled != 0u || params.reference_decal_policy != 1u || params.reference_weather_policy != 1u || params.reference_frame_policy != 1u || (params.layer_count!=2.0 && params.layer_count!=3.0 && params.layer_count!=4.0) || !qcm_map_layer_active(params.constant_registers[85]) || !qcm_298b_finite3(s.world_position) || !qcm_298b_finite3(s.world_normal) || !qcm_298b_finite3(s.view_dir)) {return qcm_298b_invalid(s);}
    qcm_298b_state accumulator = qcm_298b_zero();
    if (params.layer_count>0.0 && qcm_map_layer_active(params.constant_registers[85])) {
        precise float gate = sample_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask = 1.0;precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));
        if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color=sample_l0_color_grad(uv0,dx0,dy0);}
        if (qcm_map_layer_bit(params.constant_registers[85].x,10u)) {mask=sample_l0_mask_grad(uv0,dx0,dy0).r;}
        if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint=sample_l0_tint_grad(uv0,dx0,dy0);}
        precise float4 sampled_side = sample_l0_side_grad(uv0,dx0,dy0);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color,sample_l0_normal_grad(uv0,dx0,dy0),tint,((float4)(0.0)));
        qcm_map_layer framed = qcm_map_layer_source_frame(local,params.constant_registers[85],s.normal_transforms[0],0u,0u);
        qcm_298b_state current = qcm_298b_local(framed,params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[93]);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[85].x,0u,gate,mask,1.0,params.constant_registers[86].w,1u);
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (true) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[85],0u,weight,-1.0);}
    }
    if (params.layer_count>1.0 && qcm_map_layer_active(params.constant_registers[96])) {
        precise float gate = sample_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask = 1.0;precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));
        if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color=sample_l1_color_grad(uv1,dx1,dy1);}
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask=sample_l1_mask_grad(uv1,dx1,dy1).r;}
        if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint=sample_l1_tint_grad(uv1,dx1,dy1);}
        precise float4 sampled_side = sample_l1_side_grad(uv1,dx1,dy1);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color,sample_l1_normal_grad(uv1,dx1,dy1),tint,((float4)(0.0)));
        qcm_map_layer framed = qcm_map_layer_source_frame(local,params.constant_registers[96],s.normal_transforms[0],1u,0u);
        qcm_298b_state current = qcm_298b_local(framed,params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[104]);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate,mask,1.0,params.constant_registers[97].w,1u);
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[96],1u,weight,-1.0);}
    }
    if (params.layer_count>2.0 && qcm_map_layer_active(params.constant_registers[107])) {
        precise float gate = sample_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask = 1.0;precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));
        if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color=sample_l2_color_grad(uv2,dx2,dy2);}
        if (qcm_map_layer_bit(params.constant_registers[107].x,10u)) {mask=sample_l2_mask_grad(uv2,dx2,dy2).r;}
        if (qcm_map_layer_bit(params.constant_registers[107].x,12u)) {tint=sample_l2_tint_grad(uv2,dx2,dy2);}
        precise float4 sampled_side = sample_l2_side_grad(uv2,dx2,dy2);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],color,sample_l2_normal_grad(uv2,dx2,dy2),tint,((float4)(0.0)));
        qcm_map_layer framed = qcm_map_layer_source_frame(local,params.constant_registers[107],s.normal_transforms[0],2u,0u);
        qcm_298b_state current = qcm_298b_local(framed,params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[115]);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,gate,mask,1.0,params.constant_registers[108].w,1u);
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[107],2u,weight,-1.0);}
    }
    if (params.layer_count>3.0 && qcm_map_layer_active(params.constant_registers[118])) {
        precise float gate = sample_l3_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask = 1.0;precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));
        if (qcm_map_layer_bit(params.constant_registers[118].x,7u)) {color=sample_l3_color_grad(uv3,dx3,dy3);}
        if (qcm_map_layer_bit(params.constant_registers[118].x,10u)) {mask=sample_l3_mask_grad(uv3,dx3,dy3).r;}
        if (qcm_map_layer_bit(params.constant_registers[118].x,12u)) {tint=sample_l3_tint_grad(uv3,dx3,dy3);}
        precise float4 sampled_side = sample_l3_side_grad(uv3,dx3,dy3);
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[118],params.constant_registers[119],params.constant_registers[120],params.constant_registers[121],params.constant_registers[122],color,sample_l3_normal_grad(uv3,dx3,dy3),tint,((float4)(0.0)));
        qcm_map_layer framed = qcm_map_layer_source_frame(local,params.constant_registers[118],s.normal_transforms[0],3u,0u);
        qcm_298b_state current = qcm_298b_local(framed,params.constant_registers[118],params.constant_registers[119],params.constant_registers[120],params.constant_registers[126]);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[118].x,3u,gate,mask,1.0,params.constant_registers[119].w,1u);
        if (!qcm_298b_finite(weight)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[118],3u,weight,-1.0);}
    }
    if (!qcm_298b_state_finite(accumulator)) {return qcm_298b_invalid(s);}
    return qcm_298b_attributes(s,accumulator);
}