// Own two-prevariant source-bound Opaque reference. Native pre outputs and
// MSAA coverage are not represented by this single HDR target; mask0 discards.
// All derivatives precede sampled-data-dependent guards.
SurfaceLitAttributes evaluate_material(Surface s) {
    precise float2 uv0 = s.uv;
    if (params.layer_count>0.0&&qcm_map_layer_active(params.constant_registers[85])) {uv0=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[85]),params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],float2(f16tof32((params.constant_registers[95].x) & 65535u), f16tof32((params.constant_registers[95].x) >> 16u)).x);}
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);
    precise float2 uv1 = s.uv;
    if (params.layer_count>1.0&&qcm_map_layer_active(params.constant_registers[96])) {uv1=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[96]),params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],float2(f16tof32((params.constant_registers[106].x) & 65535u), f16tof32((params.constant_registers[106].x) >> 16u)).x);}
    precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 uv2 = s.uv;
    if (params.layer_count>2.0&&qcm_map_layer_active(params.constant_registers[107])) {uv2=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[107]),params.constant_registers[107],params.constant_registers[108],params.constant_registers[111],float2(f16tof32((params.constant_registers[117].x) & 65535u), f16tof32((params.constant_registers[117].x) >> 16u)).x);}
    precise float2 dx2 = ddx(uv2);precise float2 dy2 = ddy(uv2);
    precise float2 uv3 = s.uv;
    if (params.layer_count>3.0&&qcm_map_layer_active(params.constant_registers[118])) {uv3=qcm_map_layer_uv(s.uv,qcm_map_layer_transform(params.constant_registers[118]),params.constant_registers[118],params.constant_registers[119],params.constant_registers[122],float2(f16tof32((params.constant_registers[128].x) & 65535u), f16tof32((params.constant_registers[128].x) >> 16u)).x);}
    precise float2 dx3 = ddx(uv3);precise float2 dy3 = ddy(uv3);
    precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
    if (params.source_mode!=0u||params.face_policy!=1u||params.weight_uses_vertex_color!=1u||params.coverage_kind!=1u||params.reference_decal_policy!=1u||params.reference_weather_policy!=1u||params.reference_frame_policy!=1u||params.reference_mfp_lighting!=1u||params.reference_msaa_policy!=1u||(params.layer_count<1.0||params.layer_count>4.0)||(float(params.coverage_program)!=1.0&&float(params.coverage_program)!=2.0)||!qcm_map_layer_active(params.constant_registers[85])||!qcm_298b_finite3(s.world_position)||!qcm_298b_finite3(s.world_normal)||!qcm_298b_finite3(s.view_dir)) {return qcm_298b_invalid(s);}
    // Finite reference four positions replace uninspected CB2 sample pattern.
    // Preserve four actual T74 reads and the two own pre coverage formulas.
    precise float a0 = sample_l0_alpha_grad(uv0-0.25*dx0-0.25*dy0,dx0,dy0).r;
    precise float a1 = sample_l0_alpha_grad(uv0+0.25*dx0-0.25*dy0,dx0,dy0).r;
    precise float a2 = sample_l0_alpha_grad(uv0-0.25*dx0+0.25*dy0,dx0,dy0).r;
    precise float a3 = sample_l0_alpha_grad(uv0+0.25*dx0+0.25*dy0,dx0,dy0).r;
    // Native denominator0 exceptional/fast FP is unknown. Explicit positive
    // reference width floor only, not a captured native coefficient.
    precise float width = max(sqrt(max(dot(dx0,dx0),dot(dy0,dy0)))*params.reference_pre_width_scale,0.00000001);
    qcm_298b_prevariants_coverage pre = qcm_298b_prevariants_pre_coverage(float4(a0, a1, a2, a3),width,float(params.coverage_program));
    if (!qcm_298b_finite(pre.minimum)) {return qcm_298b_invalid(s);}
    // Direct-pre minimum/packed flag is retained; native RT0 bit3 has no
    // corresponding preview attachment, so only mask0 is projected to discard.
    if (pre.mask==0u) {discard;}
    precise float frame_factor = 1.0;
    if ((params.constant_registers[85].x&8389632u)==8389632u) {
        // Own firstfamily L5155 uses primary UV, independently of local UV.
        precise float frame_alpha = sample_l0_alpha_level(s.uv,params.reference_frame_lod).r;
        uint profile = (params.constant_registers[8].w>>3u)&15u;
        if (profile>=1u&&profile<=10u) {
            // Own Cachette profile1 live consumers L5402..5409.
            // Named finite replacements for frame-buffer slopes/biases; retain
            // both sample-dependent affine/saturate cuts. Preview destination
            // occlusion is Approximate, not native frame reconstruction.
            precise float4 c = params.reference_frame_alpha_affine;
            precise float first = saturate(c.x*frame_alpha+c.y);
            precise float second = saturate(c.z*frame_alpha+c.w);
            frame_factor=saturate(first*params.reference_frame_alpha_gain.x+second*params.reference_frame_alpha_gain.y);
        }
        if (!qcm_298b_finite(frame_alpha)) {return qcm_298b_invalid(s);}
    }
    qcm_298b_state accumulator = qcm_298b_zero();
    if (params.layer_count>0.0&&qcm_map_layer_active(params.constant_registers[85])) {
        precise float gate = sample_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));precise float4 sampled_normal = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color=sample_l0_color_grad(uv0,dx0,dy0);}
        if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint=sample_l0_tint_grad(uv0,dx0,dy0);}
        if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {sampled_normal=sample_l0_normal_grad(uv0,dx0,dy0);}
        if ((params.constant_registers[85].x&475136u)!=0u) {sampled_side=sample_l0_side_grad(uv0,dx0,dy0);}
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_prevariants_local(local,params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[93],sampled_side);
        // Independent basegate literalCOLOR0 and cumulative baseweight1.
        precise float weight = gate;precise float edge = -1.0;
        if (qcm_map_layer_bit(params.constant_registers[85].x,11u)) {
            precise float2 height_uv = uv0;precise float2 height_dx = dx0;precise float2 height_dy = dy0;
            if (qcm_map_layer_bit(params.constant_registers[85].x,6u)) {height_uv=s.uv;height_dx=primary_dx;height_dy=primary_dy;}
            precise float height = sample_l0_height_grad(height_uv,height_dx,height_dy).r;
            qcm_298b_edge bounded_edge = qcm_298b_base_edge(height,params.constant_registers[91]);
            if (!bounded_edge.valid) {return qcm_298b_invalid(s);}
            edge=bounded_edge.value;
            if (qcm_map_layer_bit(params.constant_registers[85].x,10u)) {
                precise float alpha = sample_l0_alpha_grad(uv0,dx0,dy0).r;
                precise float selected = select(qcm_map_layer_bit(params.constant_registers[85].x,23u), select(alpha>0.501960813999176, 1.0, 0.0), alpha);
                edge=selected*edge;
            }
        }
        if (!qcm_298b_finite(weight)||!qcm_298b_finite(edge)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (true) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[85],0u,weight,edge);}
    }
    if (params.layer_count>1.0&&qcm_map_layer_active(params.constant_registers[96])) {
        precise float gate = sample_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));precise float4 sampled_normal = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color=sample_l1_color_grad(uv1,dx1,dy1);}
        if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint=sample_l1_tint_grad(uv1,dx1,dy1);}
        if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {sampled_normal=sample_l1_normal_grad(uv1,dx1,dy1);}
        if ((params.constant_registers[96].x&475136u)!=0u) {sampled_side=sample_l1_side_grad(uv1,dx1,dy1);}
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_prevariants_local(local,params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[104],sampled_side);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate,1.0,1.0,params.constant_registers[97].w,1u);
        // Own later bit11clear; original bit10 T74 factor, never T75 remap.
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {
            precise float alpha = sample_l1_alpha_grad(uv1,dx1,dy1).r;
            precise float selected = select(qcm_map_layer_bit(params.constant_registers[96].x,23u), select(alpha>0.501960813999176, 1.0, 0.0), alpha);
            weight=selected*weight;
        }
        precise float edge = -1.0;
        if (!qcm_298b_finite(weight)||!qcm_298b_finite(edge)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[96],1u,weight,edge);}
    }
    if (params.layer_count>2.0&&qcm_map_layer_active(params.constant_registers[107])) {
        precise float gate = sample_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));precise float4 sampled_normal = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color=sample_l2_color_grad(uv2,dx2,dy2);}
        if (qcm_map_layer_bit(params.constant_registers[107].x,12u)) {tint=sample_l2_tint_grad(uv2,dx2,dy2);}
        if (qcm_map_layer_bit(params.constant_registers[107].x,8u)) {sampled_normal=sample_l2_normal_grad(uv2,dx2,dy2);}
        if ((params.constant_registers[107].x&475136u)!=0u) {sampled_side=sample_l2_side_grad(uv2,dx2,dy2);}
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_prevariants_local(local,params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[115],sampled_side);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,gate,1.0,1.0,params.constant_registers[108].w,1u);
        // Own later bit11clear; original bit10 T74 factor, never T75 remap.
        if (qcm_map_layer_bit(params.constant_registers[107].x,10u)) {
            precise float alpha = sample_l2_alpha_grad(uv2,dx2,dy2).r;
            precise float selected = select(qcm_map_layer_bit(params.constant_registers[107].x,23u), select(alpha>0.501960813999176, 1.0, 0.0), alpha);
            weight=selected*weight;
        }
        precise float edge = -1.0;
        if (!qcm_298b_finite(weight)||!qcm_298b_finite(edge)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[107],2u,weight,edge);}
    }
    if (params.layer_count>3.0&&qcm_map_layer_active(params.constant_registers[118])) {
        precise float gate = sample_l3_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float4 tint = ((float4)(1.0));precise float4 color = ((float4)(1.0));precise float4 sampled_side = ((float4)(0.0));precise float4 sampled_normal = ((float4)(0.0));
        if (qcm_map_layer_bit(params.constant_registers[118].x,7u)) {color=sample_l3_color_grad(uv3,dx3,dy3);}
        if (qcm_map_layer_bit(params.constant_registers[118].x,12u)) {tint=sample_l3_tint_grad(uv3,dx3,dy3);}
        if (qcm_map_layer_bit(params.constant_registers[118].x,8u)) {sampled_normal=sample_l3_normal_grad(uv3,dx3,dy3);}
        if ((params.constant_registers[118].x&475136u)!=0u) {sampled_side=sample_l3_side_grad(uv3,dx3,dy3);}
        qcm_map_layer local = qcm_map_layer_local(params.constant_registers[118],params.constant_registers[119],params.constant_registers[120],params.constant_registers[121],params.constant_registers[122],color,sampled_normal,tint,((float4)(0.0)));
        qcm_298b_state current = qcm_298b_prevariants_local(local,params.constant_registers[118],params.constant_registers[119],params.constant_registers[120],params.constant_registers[126],sampled_side);
        precise float weight = qcm_map_layer_weight(s.color,params.constant_registers[118].x,3u,gate,1.0,1.0,params.constant_registers[119].w,1u);
        // Own later bit11clear; original bit10 T74 factor, never T75 remap.
        if (qcm_map_layer_bit(params.constant_registers[118].x,10u)) {
            precise float alpha = sample_l3_alpha_grad(uv3,dx3,dy3).r;
            precise float selected = select(qcm_map_layer_bit(params.constant_registers[118].x,23u), select(alpha>0.501960813999176, 1.0, 0.0), alpha);
            weight=selected*weight;
        }
        precise float edge = -1.0;
        if (!qcm_298b_finite(weight)||!qcm_298b_finite(edge)||!qcm_298b_finite3(local.rgb)||!qcm_298b_finite3(sampled_side.rgb)) {return qcm_298b_invalid(s);}
        if (weight>=0.003921568859368563) {accumulator=qcm_298b_blend(accumulator,current,params.constant_registers[118],3u,weight,edge);}
    }
    if (!qcm_298b_state_finite(accumulator)||!qcm_298b_finite(frame_factor)) {return qcm_298b_invalid(s);}
    return qcm_298b_prevariants_attributes(s,accumulator,frame_factor);
}