// Exact program IO and complete value records.

qcm_8f07_7755_reference_carrier map_8f07_7755_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput map_8f07_7755_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace);
// File-owned local layers, UV and visibility operands. Compiled capacity is three.
// The weight scale and roughness pixel scale are explicit preview draw inputs;
// their native frame writers are not recovered. Auxiliary MRT and live scene
// descriptor composition remain outside this output.
qcm_8f07_7755_reference_carrier map_8f07_7755_reference_project(Surface s) {
    precise float3 geometric = normalize(s.world_normal);
    precise float3 coarse_dx = ddx_coarse(geometric);precise float3 coarse_dy = ddy_coarse(geometric);
    if (!qcm_8f07_7755_reference_finite4(s.color)
        ||!qcm_8f07_7755_reference_finite3(geometric)
        ||!qcm_8f07_7755_reference_finite3(s.view_dir)
        ||!qcm_8f07_7755_reference_finite3(coarse_dx)
        ||!qcm_8f07_7755_reference_finite3(coarse_dy)
        ||!(params.layer_count==1.0||params.layer_count==2.0||params.layer_count==3.0)
        ||!qcm_map_layer_active(params.constant_registers[85])) {return qcm_8f07_7755_reference_invalid();}
    qcm_8f07_7755_reference_carrier c = qcm_8f07_7755_reference_invalid();
    if (params.layer_count>0.0&&qcm_map_layer_active(params.constant_registers[85])) {
        precise float2 source_uv = qcm_map_layer_source_uv(s,params.constant_registers[85],0u,0u);
        precise float2 uv = qcm_map_layer_uv(source_uv,params.l0_uv,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
        precise float gate = sample_l0_weight_gate_level(s.uv,0.0).r;
        precise float mask = 1.0;precise float height = 0.0;
        if (qcm_map_layer_bit(params.constant_registers[85].x,10u)) {mask=sample_l0_weight_mask_level(uv,0.0).r;}
        if (qcm_map_layer_bit(params.constant_registers[85].x,11u)) {height=sample_l0_height_level(uv,0.0).r;}
        precise float initial = qcm_map_layer_color_weight(s.color,params.constant_registers[85].x,0u,gate,1u);
        precise float scaled = initial*select(qcm_map_layer_bit(params.constant_registers[85].x,28u), params.reference_height_factor, 1.0);
        precise float weight = qcm_map_layer_weight_fold(scaled,params.constant_registers[85].x,mask,height,params.constant_registers[86].w);
        if (!qcm_8f07_7755_reference_finite(weight)) {return qcm_8f07_7755_reference_invalid();}
        {
            precise float4 color = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color=sample_l0_color_level(uv,0.0);}
            precise float4 normal = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal=sample_l0_normal_level(uv,0.0);}
            precise float4 tint_mask = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint_mask=sample_l0_tint_mask_level(uv,0.0);}
            precise float4 ready = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[85].x,13u)) {ready=sample_l0_ready_level(uv,0.0);}
            precise float4 emissive = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[85].x,9u)) {emissive=sample_l0_emissive_level(uv,0.0);}
            precise float4 side_sample = ((float4)(0.0));
            if ((params.constant_registers[85].x&475136u)!=0u) {side_sample=sample_l0_thickness_level(uv,0.0);}
            qcm_map_layer local_surface = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color,normal,tint_mask,emissive);
            qcm_map_layer surface = qcm_map_layer_source_frame(local_surface,params.constant_registers[85],s.normal_transforms[0],0u,0u);
            qcm_8f07_7755_reference_carrier current = qcm_8f07_7755_reference_local(surface,params.constant_registers[85],params.constant_registers[8],params.constant_registers[86],params.constant_registers[87],params.constant_registers[90],params.constant_registers[93],ready,side_sample,weight);
            c=current;
        }
    }
    if (params.layer_count>1.0&&qcm_map_layer_active(params.constant_registers[96])) {
        precise float2 source_uv = qcm_map_layer_source_uv(s,params.constant_registers[96],1u,0u);
        precise float2 uv = qcm_map_layer_uv(source_uv,params.l1_uv,params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
        precise float gate = sample_l1_weight_gate_level(s.uv,0.0).r;
        precise float mask = 1.0;precise float height = 0.0;
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask=sample_l1_weight_mask_level(uv,0.0).r;}
        if (qcm_map_layer_bit(params.constant_registers[96].x,11u)) {height=sample_l1_height_level(uv,0.0).r;}
        precise float initial = qcm_map_layer_color_weight(s.color,params.constant_registers[96].x,1u,gate,1u);
        precise float scaled = initial*select(qcm_map_layer_bit(params.constant_registers[96].x,28u), params.reference_height_factor, 1.0);
        precise float weight = qcm_map_layer_weight_fold(scaled,params.constant_registers[96].x,mask,height,params.constant_registers[97].w);
        if (!qcm_8f07_7755_reference_finite(weight)) {return qcm_8f07_7755_reference_invalid();}
        if (weight>=0.003921568859368563) {
            precise float4 color = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color=sample_l1_color_level(uv,0.0);}
            precise float4 normal = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {normal=sample_l1_normal_level(uv,0.0);}
            precise float4 tint_mask = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint_mask=sample_l1_tint_mask_level(uv,0.0);}
            precise float4 ready = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,13u)) {ready=sample_l1_ready_level(uv,0.0);}
            precise float4 emissive = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,9u)) {emissive=sample_l1_emissive_level(uv,0.0);}
            precise float4 side_sample = ((float4)(0.0));
            if ((params.constant_registers[96].x&475136u)!=0u) {side_sample=sample_l1_thickness_level(uv,0.0);}
            qcm_map_layer local_surface = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color,normal,tint_mask,emissive);
            qcm_map_layer surface = qcm_map_layer_source_frame(local_surface,params.constant_registers[96],s.normal_transforms[0],1u,0u);
            qcm_8f07_7755_reference_carrier current = qcm_8f07_7755_reference_local(surface,params.constant_registers[96],params.constant_registers[8],params.constant_registers[97],params.constant_registers[98],params.constant_registers[101],params.constant_registers[104],ready,side_sample,weight);
            c=qcm_8f07_7755_reference_blend(c,current,params.constant_registers[96],weight);
        }
    }
    if (params.layer_count>2.0&&qcm_map_layer_active(params.constant_registers[107])) {
        precise float2 source_uv = qcm_map_layer_source_uv(s,params.constant_registers[107],2u,0u);
        precise float2 uv = qcm_map_layer_uv(source_uv,params.l2_uv,params.constant_registers[107],params.constant_registers[108],params.constant_registers[111],params.l2_atlas_phase);
        precise float gate = sample_l2_weight_gate_level(s.uv,0.0).r;
        precise float mask = 1.0;precise float height = 0.0;
        if (qcm_map_layer_bit(params.constant_registers[107].x,10u)) {mask=sample_l2_weight_mask_level(uv,0.0).r;}
        if (qcm_map_layer_bit(params.constant_registers[107].x,11u)) {height=sample_l2_height_level(uv,0.0).r;}
        precise float initial = qcm_map_layer_color_weight(s.color,params.constant_registers[107].x,2u,gate,1u);
        precise float scaled = initial*select(qcm_map_layer_bit(params.constant_registers[107].x,28u), params.reference_height_factor, 1.0);
        precise float weight = qcm_map_layer_weight_fold(scaled,params.constant_registers[107].x,mask,height,params.constant_registers[108].w);
        if (!qcm_8f07_7755_reference_finite(weight)) {return qcm_8f07_7755_reference_invalid();}
        if (weight>=0.003921568859368563) {
            precise float4 color = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color=sample_l2_color_level(uv,0.0);}
            precise float4 normal = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,8u)) {normal=sample_l2_normal_level(uv,0.0);}
            precise float4 tint_mask = ((float4)(1.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,12u)) {tint_mask=sample_l2_tint_mask_level(uv,0.0);}
            precise float4 ready = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,13u)) {ready=sample_l2_ready_level(uv,0.0);}
            precise float4 emissive = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,9u)) {emissive=sample_l2_emissive_level(uv,0.0);}
            precise float4 side_sample = ((float4)(0.0));
            if ((params.constant_registers[107].x&475136u)!=0u) {side_sample=sample_l2_thickness_level(uv,0.0);}
            qcm_map_layer local_surface = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],params.constant_registers[110],params.constant_registers[111],color,normal,tint_mask,emissive);
            qcm_map_layer surface = qcm_map_layer_source_frame(local_surface,params.constant_registers[107],s.normal_transforms[0],2u,0u);
            qcm_8f07_7755_reference_carrier current = qcm_8f07_7755_reference_local(surface,params.constant_registers[107],params.constant_registers[8],params.constant_registers[108],params.constant_registers[109],params.constant_registers[112],params.constant_registers[115],ready,side_sample,weight);
            c=qcm_8f07_7755_reference_blend(c,current,params.constant_registers[107],weight);
        }
    }
    precise float filtered = qcm_8f07_7755_reference_filtered_g(c.surface.g,geometric,coarse_dx,coarse_dy,params.reference_pixel_scale);
    c.surface=qcm_map_layer_make(c.surface.rgb,c.surface.s,filtered,c.surface.xy,c.surface.o,c.surface.e);
    c=qcm_8f07_7755_reference_post(c,params.constant_registers[8]);
    if (!qcm_8f07_7755_reference_carrier_finite(c)) {return qcm_8f07_7755_reference_invalid();}
    return c;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_8f07_7755_reference_attributes(s,map_8f07_7755_reference_project(s),params.constant_registers[8]);
}
EngineFragmentOutput map_8f07_7755_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    qcm_8f07_7755_reference_carrier c = map_8f07_7755_reference_project(s);
    if (!c.valid) {discard;}
    SurfaceLitAttributes a = qcm_8f07_7755_reference_attributes(s,c,params.constant_registers[8]);
    precise float3 hdr = qcm_8f07_7755_reference_shade(s,a,c.opacity);
    precise float3 visibility = qcm_8f07_7755_reference_visibility(s,a,c,params.constant_registers[8]);
    precise float loss = qcm_8f07_7755_reference_loss(visibility,c,params.constant_registers[8]);
    if (!qcm_8f07_7755_reference_finite3(hdr)||!qcm_8f07_7755_reference_finite(loss)) {discard;}
    // Own ordinary branch21906..21911, threshold2^-14 and RT1 loss retained.
    // Special3253&1 output/dual-RT destination is outside reference frame0.
    if (!(max(max(hdr.x,max(hdr.y,hdr.z)),loss)>0.00006103515625)) {discard;}
    precise float3 color = hdr;
    precise float view_mode = frame.environment.w;
    if (view_mode>=1.0&&view_mode<=6.0) {color=engine_debug(s,a,view_mode);}
    // Paired opaque reference composes prepass depth; mode3 carrier remains
    // separate. Original MRT/destination/pixel/frame equality is unproved.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}