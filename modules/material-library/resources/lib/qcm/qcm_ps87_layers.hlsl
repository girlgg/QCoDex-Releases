// Complete value records and forward-used function declarations.
struct qcm_ps87_layers_result {
    bool valid;
    qcm_ps87_reference_carrier carrier;
};
qcm_ps87_layers_result qcm_ps87_layers_result_make(bool valid, qcm_ps87_reference_carrier carrier);
qcm_ps87_layers_result qcm_ps87_layers_fold(Surface s);
// Shared native PS87 ordered material fold; four compiled ordinals.
// requires: qcm_ps87_reference
// Independent preparation and lighting projections remain with each program.

qcm_ps87_layers_result qcm_ps87_layers_result_make(bool valid, qcm_ps87_reference_carrier carrier) { qcm_ps87_layers_result result_struct = {valid, carrier}; return result_struct; }

qcm_ps87_layers_result qcm_ps87_layers_fold(Surface s) {
    qcm_ps87_layers_result invalid = (qcm_ps87_layers_result)0;
    precise float2 source_uv0 = qcm_map_layer_source_uv(s,params.constant_registers[85],0u,0u);
    precise float2 uv0 = qcm_map_layer_uv(source_uv0,params.l0_uv,params.constant_registers[85],
        params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);
    precise float2 source_uv1 = qcm_map_layer_source_uv(s,params.constant_registers[96],1u,0u);
    precise float2 uv1 = qcm_map_layer_uv(source_uv1,params.l1_uv,params.constant_registers[96],
        params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
    precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 source_uv2 = qcm_map_layer_source_uv(s,params.constant_registers[107],2u,0u);
    precise float2 uv2 = qcm_map_layer_uv(source_uv2,params.l2_uv,params.constant_registers[107],
        params.constant_registers[108],params.constant_registers[111],params.l2_atlas_phase);
    precise float2 dx2 = ddx(uv2);precise float2 dy2 = ddy(uv2);
    precise float2 source_uv3 = qcm_map_layer_source_uv(s,params.constant_registers[118],3u,0u);
    precise float2 uv3 = qcm_map_layer_uv(source_uv3,params.l3_uv,params.constant_registers[118],
        params.constant_registers[119],params.constant_registers[122],params.l3_atlas_phase);
    precise float2 dx3 = ddx(uv3);precise float2 dy3 = ddy(uv3);
    precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
    if (params.layer_count<1u||params.layer_count>4u
        ||!qcm_ps87_reference_finite3(s.world_position)
        ||!qcm_ps87_reference_finite3(s.view_dir)
        ||!qcm_ps87_reference_finite3(s.world_normal)
        ||!qcm_map_layer_active(params.constant_registers[85])) {return invalid;}
    // Native base %458/%1078 initializes independently of eager gate/height.
    // Later weights and their native height fold remain live below. The
    // paired depth pass, encoded transport and geometry are input contracts.
    precise float4 color0 = ((float4)(1.0));
    precise float4 normal0 = ((float4)(0.0));
    precise float4 tint0 = ((float4)(1.0));
    precise float3 thin0 = ((float3)(0.0));
    precise float4 side0 = ((float4)(0.0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color0=sample_l0_color_grad(uv0,dx0,dy0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal0=sample_l0_normal_grad(uv0,dx0,dy0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint0=sample_l0_tint_mask_grad(uv0,dx0,dy0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,13u)) {thin0=sample_l0_thin_grad(uv0,dx0,dy0).rgb;}
    if ((params.constant_registers[85].x&0x74000u)!=0u) {side0=sample_l0_side_grad(uv0,dx0,dy0);}
    // This output has no emission producer; the shared contract checks it.
    qcm_map_layer raw_local0 = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[89],color0,normal0,tint0,((float4)(0.0)));
    // Own latentSide/MFP/ready consume local RGB before source-frame xy mapping.
    qcm_map_layer mapped0 = qcm_map_layer_source_frame(raw_local0,params.constant_registers[85],
        s.normal_transforms[0],0u,0u);
    qcm_ps87_reference_carrier current0 = qcm_ps87_reference_local(mapped0,params.constant_registers[85],
        params.constant_registers[86],params.constant_registers[87],params.constant_registers[90],params.constant_registers[93],side0,thin0);
    if (!qcm_ps87_reference_finite_carrier(current0)) {return invalid;}
    qcm_ps87_reference_carrier accumulator = current0;
    if (params.layer_count>=2u) {
        precise float gate1 = sample_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float height1 = 1.0;
        precise float mask1 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[96].x,11u)) {height1=sample_l1_height_grad(uv1,dx1,dy1).r;}
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask1=sample_l1_weight_mask_grad(uv1,dx1,dy1).r;}
        // Corrected own producer: Surface.color is [physical A,R,G,B], so
        // ordinal1 selects physical R, not an RGBA-labelled donor lane.
        // Native %920..%959 multiplies the current height fold by T74,
        // applying the independently authored bit23 threshold when enabled.
        precise float weight1 = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,
            gate1,mask1,height1,params.constant_registers[97].w,1u);
        if (!qcm_ps87_reference_finite(gate1)||!qcm_ps87_reference_finite(height1)
            ||!qcm_ps87_reference_finite(mask1)
            ||!qcm_ps87_reference_finite(weight1)) {return invalid;}
        if (weight1>=0.003921568859368563) {
            precise float4 color1 = ((float4)(1.0));
            precise float4 normal1 = ((float4)(0.0));
            precise float4 tint1 = ((float4)(1.0));
            precise float3 thin1 = ((float3)(0.0));
            precise float4 side1 = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color1=sample_l1_color_grad(uv1,dx1,dy1);}
            if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {normal1=sample_l1_normal_grad(uv1,dx1,dy1);}
            if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint1=sample_l1_tint_mask_grad(uv1,dx1,dy1);}
            if (qcm_map_layer_bit(params.constant_registers[96].x,13u)) {thin1=sample_l1_thin_grad(uv1,dx1,dy1).rgb;}
            if ((params.constant_registers[96].x&0x74000u)!=0u) {side1=sample_l1_side_grad(uv1,dx1,dy1);}
            // This output has no emission producer; the shared contract checks it.
            qcm_map_layer raw_local1 = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],
                params.constant_registers[99],params.constant_registers[100],color1,normal1,tint1,((float4)(0.0)));
            // Own latentSide/MFP/ready consume local RGB before source-frame xy mapping.
            qcm_map_layer mapped1 = qcm_map_layer_source_frame(raw_local1,params.constant_registers[96],
                s.normal_transforms[0],1u,0u);
            qcm_ps87_reference_carrier current1 = qcm_ps87_reference_local(mapped1,params.constant_registers[96],
                params.constant_registers[97],params.constant_registers[98],params.constant_registers[101],params.constant_registers[104],side1,thin1);
            if (!qcm_ps87_reference_finite_carrier(current1)) {return invalid;}
            accumulator=qcm_ps87_reference_blend(accumulator,current1,params.constant_registers[96],weight1);
        }
    }
    if (params.layer_count>=3u) {
        precise float gate2 = sample_l2_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float height2 = 1.0;
        precise float mask2 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[107].x,11u)) {height2=sample_l2_height_grad(uv2,dx2,dy2).r;}
        if (qcm_map_layer_bit(params.constant_registers[107].x,10u)) {mask2=sample_l2_weight_mask_grad(uv2,dx2,dy2).r;}
        // Corrected own producer: Surface.color is [physical A,R,G,B], so
        // ordinal2 selects physical G, not an RGBA-labelled donor lane.
        // The same native mask recurrence applies at every later ordinal.
        precise float weight2 = qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,
            gate2,mask2,height2,params.constant_registers[108].w,1u);
        if (!qcm_ps87_reference_finite(gate2)||!qcm_ps87_reference_finite(height2)
            ||!qcm_ps87_reference_finite(mask2)
            ||!qcm_ps87_reference_finite(weight2)) {return invalid;}
        if (weight2>=0.003921568859368563) {
            precise float4 color2 = ((float4)(1.0));
            precise float4 normal2 = ((float4)(0.0));
            precise float4 tint2 = ((float4)(1.0));
            precise float3 thin2 = ((float3)(0.0));
            precise float4 side2 = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color2=sample_l2_color_grad(uv2,dx2,dy2);}
            if (qcm_map_layer_bit(params.constant_registers[107].x,8u)) {normal2=sample_l2_normal_grad(uv2,dx2,dy2);}
            if (qcm_map_layer_bit(params.constant_registers[107].x,12u)) {tint2=sample_l2_tint_mask_grad(uv2,dx2,dy2);}
            if (qcm_map_layer_bit(params.constant_registers[107].x,13u)) {thin2=sample_l2_thin_grad(uv2,dx2,dy2).rgb;}
            if ((params.constant_registers[107].x&0x74000u)!=0u) {side2=sample_l2_side_grad(uv2,dx2,dy2);}
            // This output has no emission producer; the shared contract checks it.
            qcm_map_layer raw_local2 = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],
                params.constant_registers[110],params.constant_registers[111],color2,normal2,tint2,((float4)(0.0)));
            // Own latentSide/MFP/ready consume local RGB before source-frame xy mapping.
            qcm_map_layer mapped2 = qcm_map_layer_source_frame(raw_local2,params.constant_registers[107],
                s.normal_transforms[0],2u,0u);
            qcm_ps87_reference_carrier current2 = qcm_ps87_reference_local(mapped2,params.constant_registers[107],
                params.constant_registers[108],params.constant_registers[109],params.constant_registers[112],params.constant_registers[115],side2,thin2);
            if (!qcm_ps87_reference_finite_carrier(current2)) {return invalid;}
            accumulator=qcm_ps87_reference_blend(accumulator,current2,params.constant_registers[107],weight2);
        }
    }
    if (params.layer_count>=4u) {
        precise float gate3 = sample_l3_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float height3 = 1.0;
        precise float mask3 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[118].x,11u)) {height3=sample_l3_height_grad(uv3,dx3,dy3).r;}
        if (qcm_map_layer_bit(params.constant_registers[118].x,10u)) {mask3=sample_l3_weight_mask_grad(uv3,dx3,dy3).r;}
        // Corrected own producer: Surface.color is [physical A,R,G,B], so
        // ordinal3 selects physical B, not an RGBA-labelled donor lane.
        // The same native mask recurrence applies at every later ordinal.
        precise float weight3 = qcm_map_layer_weight(s.color,params.constant_registers[118].x,3u,
            gate3,mask3,height3,params.constant_registers[119].w,1u);
        if (!qcm_ps87_reference_finite(gate3)||!qcm_ps87_reference_finite(height3)
            ||!qcm_ps87_reference_finite(mask3)
            ||!qcm_ps87_reference_finite(weight3)) {return invalid;}
        if (weight3>=0.003921568859368563) {
            precise float4 color3 = ((float4)(1.0));
            precise float4 normal3 = ((float4)(0.0));
            precise float4 tint3 = ((float4)(1.0));
            precise float3 thin3 = ((float3)(0.0));
            precise float4 side3 = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[118].x,7u)) {color3=sample_l3_color_grad(uv3,dx3,dy3);}
            if (qcm_map_layer_bit(params.constant_registers[118].x,8u)) {normal3=sample_l3_normal_grad(uv3,dx3,dy3);}
            if (qcm_map_layer_bit(params.constant_registers[118].x,12u)) {tint3=sample_l3_tint_mask_grad(uv3,dx3,dy3);}
            if (qcm_map_layer_bit(params.constant_registers[118].x,13u)) {thin3=sample_l3_thin_grad(uv3,dx3,dy3).rgb;}
            if ((params.constant_registers[118].x&0x74000u)!=0u) {side3=sample_l3_side_grad(uv3,dx3,dy3);}
            // This output has no emission producer; the shared contract checks it.
            qcm_map_layer raw_local3 = qcm_map_layer_local(params.constant_registers[118],params.constant_registers[119],params.constant_registers[120],
                params.constant_registers[121],params.constant_registers[122],color3,normal3,tint3,((float4)(0.0)));
            // Own latentSide/MFP/ready consume local RGB before source-frame xy mapping.
            qcm_map_layer mapped3 = qcm_map_layer_source_frame(raw_local3,params.constant_registers[118],
                s.normal_transforms[0],3u,0u);
            qcm_ps87_reference_carrier current3 = qcm_ps87_reference_local(mapped3,params.constant_registers[118],
                params.constant_registers[119],params.constant_registers[120],params.constant_registers[123],params.constant_registers[126],side3,thin3);
            if (!qcm_ps87_reference_finite_carrier(current3)) {return invalid;}
            accumulator=qcm_ps87_reference_blend(accumulator,current3,params.constant_registers[118],weight3);
        }
    }
    if (!qcm_ps87_reference_finite_carrier(accumulator)) {return invalid;}
    // Explicit ordinary classification/no overlay/no weather forwarding leaves
    // this exact local composite. No source texture/real ordinal is discarded.
    return qcm_ps87_layers_result_make(true,accumulator);
}