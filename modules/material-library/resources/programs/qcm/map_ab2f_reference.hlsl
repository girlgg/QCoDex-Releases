// Exact program IO and complete value records.

qcm_ab2f_reference_varyings map_ab2f_reference_vertex(qcm_ab2f_reference_input input);
qcm_ab2f_reference_carrier map_ab2f_reference_invalid();
qcm_ab2f_reference_carrier map_ab2f_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput map_ab2f_reference_fragment(qcm_ab2f_reference_varyings input, bool front : SV_IsFrontFace);
float4 map_ab2f_reference_wire(qcm_ab2f_reference_varyings input) : SV_Target0;
// Private own ab2f entry. Master namespace intentionally not qcm_.
// Native colour2 shader, record layout and supported recurrence features are checked by the provider.
qcm_ab2f_reference_varyings map_ab2f_reference_vertex(qcm_ab2f_reference_input input) {
    return qcm_ab2f_reference_vertex(input);
}
qcm_ab2f_reference_carrier map_ab2f_reference_invalid() {
    qcm_ab2f_reference_local local = qcm_ab2f_reference_local_make(float3(1, 0, 1),0.04,0.5,((float2)(0)),1.0,
        ((float3)(0)),0.003921568859368563);
    return qcm_ab2f_reference_carrier_make(local,1.0,float3(0, 0, 1),float3(1, 0, 1),((float3)(0.04)),0.5,false);
}
qcm_ab2f_reference_carrier map_ab2f_reference_project(Surface s) {
    if (params.layer_count<1u||params.layer_count>2u||!qcm_map_layer_active(params.constant_registers[85])) {return map_ab2f_reference_invalid();}
    // The compiled preview has two descriptor sets. Instance count is read
    // from its file; the native shader loop and selectors are not a tuple.
    precise float2 uv0 = qcm_map_layer_uv(s.uv_layers[0],params.l0_uv,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    precise float2 uv1 = qcm_map_layer_uv(s.uv_layers[1],params.l1_uv,params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
    if (!qcm_ab2f_reference_uv_domain(uv0)||!qcm_ab2f_reference_uv_domain(uv1)||!qcm_ab2f_reference_unorm(s.color)) {return map_ab2f_reference_invalid();}
    precise float4 gate0 = sample_l0_gate_level(s.uv_layers[0],0.0);
    precise float opacity = qcm_map_layer_color_weight(s.color,params.constant_registers[85].x,0u,gate0.r,1u);
    if (!qcm_ab2f_reference_unorm(gate0)||!qcm_ab2f_reference_finite(opacity)) {return map_ab2f_reference_invalid();}
    precise float4 color0 = ((float4)(1));
    if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color0=sample_l0_color_level(uv0,0.0);}
    precise float4 normal0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal0=sample_l0_normal_level(uv0,0.0);}
    precise float4 tint_mask0 = ((float4)(1));
    if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint_mask0=sample_l0_tint_mask_level(uv0,0.0);}
    precise float4 ready0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,13u)) {ready0=sample_l0_ready_level(uv0,0.0);}
    precise float4 thickness0 = ((float4)(0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,14u)) {thickness0=sample_l0_thickness_level(uv0,0.0);}
    if (!qcm_ab2f_reference_unorm(color0)||!qcm_ab2f_reference_unorm(normal0)||!qcm_ab2f_reference_unorm(tint_mask0)||!qcm_ab2f_reference_unorm(ready0)||!qcm_ab2f_reference_unorm(thickness0)) {return map_ab2f_reference_invalid();}
    qcm_ab2f_reference_local current0 = qcm_ab2f_reference_local_make(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color0,normal0,tint_mask0,ready0,thickness0,float4(1, 0, 0, 1));
    qcm_ab2f_reference_local local = current0;
    if (params.layer_count>=2u&&qcm_map_layer_active(params.constant_registers[96])) {
        precise float4 gate1 = sample_l1_gate_level(s.uv_layers[0],0.0);
        precise float height1 = 1.0;precise float mask1 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[96].x,11u)) {height1=sample_l1_height_level(uv1,0.0).r;}
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask1=sample_l1_weight_mask_level(uv1,0.0).r;}
        precise float weight1 = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate1.r,mask1,height1,params.constant_registers[97].w,1u);
        if (!qcm_ab2f_reference_unorm(gate1)||!qcm_ab2f_reference_finite(height1)||!qcm_ab2f_reference_finite(mask1)||!qcm_ab2f_reference_finite(weight1)) {return map_ab2f_reference_invalid();}
        if (weight1>=0.003921568859368563) {
            precise float4 color1 = ((float4)(1));
            if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color1=sample_l1_color_level(uv1,0.0);}
            precise float4 normal1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {normal1=sample_l1_normal_level(uv1,0.0);}
            precise float4 tint_mask1 = ((float4)(1));
            if (qcm_map_layer_bit(params.constant_registers[96].x,12u)) {tint_mask1=sample_l1_tint_mask_level(uv1,0.0);}
            precise float4 ready1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,13u)) {ready1=sample_l1_ready_level(uv1,0.0);}
            precise float4 thickness1 = ((float4)(0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,14u)) {thickness1=sample_l1_thickness_level(uv1,0.0);}
            if (!qcm_ab2f_reference_unorm(color1)||!qcm_ab2f_reference_unorm(normal1)||!qcm_ab2f_reference_unorm(tint_mask1)||!qcm_ab2f_reference_unorm(ready1)||!qcm_ab2f_reference_unorm(thickness1)) {return map_ab2f_reference_invalid();}
            qcm_ab2f_reference_local current1 = qcm_ab2f_reference_local_make(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color1,normal1,tint_mask1,ready1,thickness1,s.normal_transforms[0]);
            local=qcm_ab2f_reference_blend(local,current1,params.constant_registers[96],weight1);
        }
    }
    return qcm_ab2f_reference_carrier_make(s,local,opacity,params.constant_registers[8]);
}
SurfaceLitAttributes evaluate_material(Surface s) {return qcm_ab2f_reference_attributes(map_ab2f_reference_project(s));}
uint evaluate_coverage(Surface s) {
    // Native pre7755 has no texture/coverage and is strictly validated. Own
    // main late discard runs in the selected custom fragment, not cutoff.
    return select(s.material_values[2].w==1.0, 0xffffffffu, 0u);
}
EngineFragmentOutput map_ab2f_reference_fragment(qcm_ab2f_reference_varyings input, bool front : SV_IsFrontFace) {
    Surface s = qcm_ab2f_reference_surface(input,front);qcm_ab2f_reference_carrier c = map_ab2f_reference_project(s);
    qcm_ab2f_reference_ibl i = qcm_ab2f_reference_ibl_make(s,c);qcm_ab2f_reference_light output = qcm_ab2f_reference_shade(s,c,i);
    precise float3 capped = min(output.rgb,((float3)(32255.0)));
    precise float visibility = max(i.visibility.r,max(i.visibility.g,i.visibility.b));
    precise float greatest = max(max(capped.r,max(capped.g,capped.b)),visibility);
    if (!output.valid||!qcm_ab2f_reference_finite3(i.visibility)||greatest<=0.00006103515625) {discard;}
    precise float3 color = capped;precise float mode = frame.environment.w;
    if (mode>=1.0&&mode<=6.0) {color=engine_debug(s,qcm_ab2f_reference_attributes(c),mode);}
    // SingleOpaque paired-pass policy: original main RT0alpha0 is documented,
    // never called originalOpaque. LateRGB/visibility is before highlighting.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}
float4 map_ab2f_reference_wire(qcm_ab2f_reference_varyings input) : SV_Target0 {
    return float4(0.20, 0.23, 0.28, 1.0);
}