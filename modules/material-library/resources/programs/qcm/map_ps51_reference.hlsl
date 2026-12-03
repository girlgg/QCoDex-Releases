// Exact program IO and complete value records.

SurfaceLitAttributes evaluate_material(Surface s);
// Native encoded response and file-owned angular/distance fade.
// Frame distance multiplier zero is an authored preview choice; the material
// coefficients are always read from the current packet, never fixed to one.
SurfaceLitAttributes evaluate_material(Surface s) {
    precise float2 source_uv0 = qcm_map_layer_source_uv(s,params.constant_registers[85],0u,0u);
    precise float2 source_uv1 = qcm_map_layer_source_uv(s,params.constant_registers[96],1u,0u);
    precise float2 uv0 = qcm_map_layer_uv(source_uv0,params.l0_uv,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    precise float2 uv1 = qcm_map_layer_uv(source_uv1,params.l1_uv,params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 pdx = ddx(s.uv);precise float2 pdy = ddy(s.uv);
    if ((params.layer_count!=1.0&&params.layer_count!=2.0)||!qcm_map_layer_active(params.constant_registers[85])) {
        return qcm_ps51_reference_invalid(s);
    }
    precise float4 color0 = ((float4)(1));
    if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color0=sample_l0_color_grad(uv0,dx0,dy0);}
    precise float4 normal0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal0=sample_l0_normal_grad(uv0,dx0,dy0);}
    precise float4 tint_mask0 = ((float4)(1));
    if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint_mask0=sample_l0_tint_mask_grad(uv0,dx0,dy0);}
    precise float4 emissive0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,9u)) {emissive0=sample_l0_emissive_grad(uv0,dx0,dy0);}
    precise float4 thin0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,13u)) {thin0=sample_l0_thin_grad(uv0,dx0,dy0);}
    precise float4 side0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,14u)) {side0=sample_l0_side_grad(uv0,dx0,dy0);}
    qcm_map_layer local0 = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color0,normal0,tint_mask0,emissive0);
    qcm_map_layer mapped0 = qcm_map_layer_source_frame(local0,params.constant_registers[85],s.normal_transforms[0],0u,0u);
    precise float3 ready0 = qcm_ps51_reference_ready(params.constant_registers[85],params.constant_registers[87],thin0.rgb,side0);
    if (!qcm_ps51_reference_finite3(ready0)) {return qcm_ps51_reference_invalid(s);}
    qcm_map_layer accumulator = mapped0;precise float3 ready = ready0;
    if (params.layer_count>=2.0&&qcm_map_layer_active(params.constant_registers[96])) {
        precise float gate1 = sample_l1_gate_grad(s.uv,pdx,pdy).r;
        precise float mask1 = 1.0;precise float height1 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask1=sample_l1_height_grad(uv1,dx1,dy1).r;}
        if (qcm_map_layer_bit(params.constant_registers[96].x,11u)) {height1=sample_l1_weight_height_grad(uv1,dx1,dy1).r;}
        precise float weight1 = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate1,mask1,height1,params.constant_registers[97].w,1u);
        if (!qcm_ps51_reference_finite(weight1)) {return qcm_ps51_reference_invalid(s);}
        if (weight1>=0.003921568859368563) {
            precise float4 color1 = ((float4)(1));
            if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color1=sample_l1_color_grad(uv1,dx1,dy1);}
            precise float4 normal1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {normal1=sample_l1_normal_grad(uv1,dx1,dy1);}
            precise float4 tint_mask1 = ((float4)(1));
            if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint_mask1=sample_l1_tint_mask_grad(uv1,dx1,dy1);}
            precise float4 emissive1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,9u)) {emissive1=sample_l1_emissive_grad(uv1,dx1,dy1);}
            precise float4 thin1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,13u)) {thin1=sample_l1_thin_grad(uv1,dx1,dy1);}
            precise float4 side1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,14u)) {side1=sample_l1_side_grad(uv1,dx1,dy1);}
            qcm_map_layer local1 = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color1,normal1,tint_mask1,emissive1);
            qcm_map_layer mapped1 = qcm_map_layer_source_frame(local1,params.constant_registers[96],s.normal_transforms[0],1u,0u);
            precise float3 ready1 = qcm_ps51_reference_ready(params.constant_registers[96],params.constant_registers[98],thin1.rgb,side1);
            if (!qcm_ps51_reference_finite3(ready1)) {return qcm_ps51_reference_invalid(s);}
            accumulator=qcm_map_layer_blend(accumulator,mapped1,params.constant_registers[96].x,weight1);
            ready=qcm_ps51_reference_ready_blend(ready,ready1,params.constant_registers[96].x,weight1);
        }
    }
    precise float4 operands = asfloat(params.constant_registers[21]);
    precise float fade = qcm_map_layer_fade(operands,s.world_normal,s.view_dir,0.0,0.0);
    if (!qcm_ps51_reference_finite(fade)) {return qcm_ps51_reference_invalid(s);}
    qcm_ps51_reference_faded projected = qcm_ps51_reference_finish(accumulator,ready,params.constant_registers[23],fade);
    return qcm_ps51_reference_attributes(s,projected);
}