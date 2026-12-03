// Exact program IO and complete value records.

bool de1d_reference_policy();
qcm_de1d_layer de1d_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput de1d_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace);
float4 de1d_reference_wire(VertexOutput input) : SV_Target0;
// Own de1d custom finite projection; original paired MRT states retained in gate.
bool de1d_reference_policy() {
    return (params.layer_count==1.0||params.layer_count==2.0)
        &&params.reference_instance_flags==64u&&params.reference_distance_scale==1.0
        &&params.reference_season_base==0.0&&params.reference_pixel_scale==0.0
        &&all(params.reference_emission_scales==((float2)(1.0)))
        &&all(params.reference_weather_controls==((float4)(0.0)))
        &&params.reference_frame_special==0u&&params.reference_overlay==0u&&params.reference_screen==0u
        &&params.reference_state==1u&&params.reference_sampling==1u&&params.reference_lighting==1u
        &&params.reference_pose==1u&&params.reference_fog_density==0.001;
}
qcm_de1d_layer de1d_reference_project(Surface s) {
    precise float2 uv0 = qcm_de1d_uv(s.uv,params.l0_uv,params.constant_registers[85],params.constant_registers[89]);
    precise float2 dx0 = ddx_fine(uv0);precise float2 dy0 = ddy_fine(uv0);precise float2 primary_dx = ddx_fine(s.uv);precise float2 primary_dy = ddy_fine(s.uv);
    precise float4 color0 = sample_l0_color_grad(uv0,dx0,dy0);precise float4 normal0 = sample_l0_normal_grad(uv0,dx0,dy0);
    precise float4 medium0 = sample_l0_medium_grad(uv0,dx0,dy0);
    // Gate/T81 has original RAW primary UV, never transformed local UV.
    precise float gate0 = sample_l0_gate_grad(s.uv,primary_dx,primary_dy).r;
    precise float4 tint0 = ((float4)(0.0));precise float4 emission0 = ((float4)(0.0));precise float season = 0.0;
    if (qcm_de1d_bit(params.constant_registers[85].x,13u)) {tint0=sample_l0_tint_grad(uv0,dx0,dy0);}
    if (qcm_de1d_bit(params.constant_registers[85].x,9u)) {emission0=sample_l0_emission_grad(uv0,dx0,dy0);}
    if ((params.constant_registers[8].y&6u)==6u) {season=sample_season_grad(s.uv,primary_dx,primary_dy).r;}
    precise float weight0 = qcm_de1d_weight(s.color,0u,gate0,1.0,params.constant_registers[85]);
    // Original first assignment always executes even when weightA is0.
    qcm_de1d_layer c = qcm_de1d_local(params.constant_registers[85],params.constant_registers[8],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[93],color0,normal0,tint0,medium0,emission0,weight0,params.reference_emission_scales);
    c.valid=de1d_reference_policy()&&qcm_de1d_reference_frame_domain()&&qcm_de1d_finite4(s.color)&&qcm_de1d_finite4(color0)
        &&qcm_de1d_finite4(normal0)&&qcm_de1d_finite4(medium0)&&qcm_de1d_finite4(tint0)
        &&qcm_de1d_finite4(emission0)&&qcm_de1d_finite(gate0)&&qcm_de1d_finite(season);
    if (params.layer_count==2.0) {
        precise float2 uv1 = qcm_de1d_uv(s.uv,params.l1_uv,params.constant_registers[96],params.constant_registers[100]);
        precise float2 dx1 = ddx_fine(uv1);precise float2 dy1 = ddy_fine(uv1);
        precise float gate1 = sample_l1_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask = sample_l1_mask_grad(uv1,dx1,dy1).r;
        precise float weight1 = qcm_de1d_weight(s.color,1u,gate1,mask,params.constant_registers[96]);
        precise float4 color1 = sample_l1_color_grad(uv1,dx1,dy1);precise float4 normal1 = sample_l1_normal_grad(uv1,dx1,dy1);
        precise float4 medium1 = sample_l1_medium_grad(uv1,dx1,dy1);
        if (weight1>0.00000011899999918796311) {
            qcm_de1d_layer local = qcm_de1d_local(params.constant_registers[96],params.constant_registers[8],params.constant_registers[97],params.constant_registers[98],
                params.constant_registers[99],params.constant_registers[104],color1,normal1,((float4)(0.0)),medium1,((float4)(0.0)),weight1,params.reference_emission_scales);
            c=qcm_de1d_blend(c,local,weight1,params.constant_registers[96]);
        }
        c.valid=c.valid&&qcm_de1d_finite4(color1)&&qcm_de1d_finite4(normal1)&&qcm_de1d_finite4(medium1)
            &&qcm_de1d_finite(gate1)&&qcm_de1d_finite(mask)&&qcm_de1d_finite(weight1);
    }
    return qcm_de1d_post(s,c,params.constant_registers[8],params.constant_registers[21],params.constant_registers[23],params.constant_registers[36],params.constant_registers[83],
        season,params.reference_instance_flags,params.reference_distance_scale,params.reference_season_base,params.reference_weather_controls);
}
SurfaceLitAttributes evaluate_material(Surface s) {return qcm_de1d_attributes(s,de1d_reference_project(s),params.constant_registers[8]);}
EngineFragmentOutput de1d_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace) {
    Surface s = engine_surface(input,front);qcm_de1d_layer c = de1d_reference_project(s);
    if (!qcm_de1d_carrier_finite(c)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
    SurfaceLitAttributes a = qcm_de1d_attributes(s,c,params.constant_registers[8]);precise float no_v = saturate(dot(normalize(a.normal),s.view_dir));
    precise float3 tint = qcm_de1d_angular_tint(c,no_v,params.constant_registers[8]);precise float energy = qcm_de1d_reference_energy(c,no_v);
    precise float3 transmission = qcm_de1d_transmission(c,tint,energy);
    if (!qcm_de1d_finite3(transmission)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
    precise float mode = frame.environment.w;precise float3 hdr = ((float3)(0.0));
    if (mode>=1.0&&mode<=6.0) {hdr=engine_debug(s,a,mode);}
    else {
        // Common front lighting remains the explicitly finite preview service.
        // Own backlighting keeps environment NoV and each light absNoL apart.
        precise float3 environment_back = ((float3)(0.0));
        if (frame.environment.y>0.0) {
            environment_back=(sh_irradiance(-normalize(a.normal))*(tint*energy)/PI)*frame.environment.y;
        }
        precise float3 light_back = qcm_de1d_reference_light_back(s,c,params.constant_registers[8]);
        precise float3 ordinary = engine_shade(s,a,false)+light_back+environment_back;
        // NoNativeScreen external scene contribution is0, independent of the
        // LOCAL transmission factor and all ordinary/back lighting energy.
        precise float3 no_screen = transmission*((float3)(0.0));
        // AnalyticFogReference explicitly replaces native depth/frame fog
        // integration. Nonzero C36/T5 still drives this finite depth input.
        precise float attenuation = exp2(-max(c.season_depth,0.0)*params.reference_fog_density);
        hdr=(ordinary*c.opacity+no_screen)*attenuation;
    }
    if (!qcm_de1d_finite3(hdr)) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
    // Own25223..25474 ordinary late coverage. For every finite HDR, max1
    // passes; original special frame branch has explicit reference off.
    precise float late = max(max(hdr.x,max(hdr.y,hdr.z)),1.0);
    if (!(late>0.00006103515625)) {discard;}
    return EngineFragmentOutput_make(float4(engine_highlight(min(hdr,((float3)(32255.0)))), 1.0),0xffffffffu);
}
float4 de1d_reference_wire(VertexOutput input) : SV_Target0 {
    return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.world_normal).z)))), 1.0);
}