// Exact program IO and complete value records.

qcm_2f610_reference_carrier map_2f610_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput map_2f610_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace);
// Own PS2f610 capacity3 reference projection. Current native input contracts supply source values.
// Twenty fixed Native material slots; inactive ordinals are never requested.
// Original eager sample duties are retained at their actual source UV/roles.
// All derivatives precede weight/texture dependent control.
qcm_2f610_reference_carrier map_2f610_reference_project(Surface s) {
    precise float2 source_uv0 = qcm_map_layer_source_uv(s,params.constant_registers[85],0u,params.source_mode);
    precise float2 uv0 = qcm_map_layer_uv(source_uv0,params.l0_uv,params.constant_registers[85],
        params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    precise float2 dx0 = ddx(uv0);precise float2 dy0 = ddy(uv0);
    precise float2 source_uv1 = qcm_map_layer_source_uv(s,params.constant_registers[96],1u,params.source_mode);
    precise float2 uv1 = qcm_map_layer_uv(source_uv1,params.l1_uv,params.constant_registers[96],
        params.constant_registers[97],params.constant_registers[100],params.l1_atlas_phase);
    precise float2 dx1 = ddx(uv1);precise float2 dy1 = ddy(uv1);
    precise float2 source_uv2 = qcm_map_layer_source_uv(s,params.constant_registers[107],2u,params.source_mode);
    precise float2 uv2 = qcm_map_layer_uv(source_uv2,params.l2_uv,params.constant_registers[107],
        params.constant_registers[108],params.constant_registers[111],params.l2_atlas_phase);
    precise float2 dx2 = ddx(uv2);precise float2 dy2 = ddy(uv2);
    precise float2 primary_dx = ddx(s.uv);precise float2 primary_dy = ddy(s.uv);
    if (params.layer_count<1u
        || params.layer_count>3u
        || params.source_mode!=0u
        || params.face_policy!=1u
        || params.reference_frame_policy!=1u
        || params.reference_animation_policy!=1u
        || params.reference_scene_media_table_policy!=1u
        || params.reference_decal_policy!=1u
        || params.reference_weather_policy!=1u
        || params.reference_classification_policy!=1u
        || params.reference_screen_policy!=1u
        || params.reference_glint_policy!=1u
        || params.reference_lighting_policy!=1u
        || params.reference_sampler_policy!=1u
        || !qcm_2f610_reference_finite3(s.world_position)
        || !qcm_2f610_reference_finite3(s.view_dir)
        || !qcm_2f610_reference_finite3(s.world_normal)
        || !qcm_2f610_reference_finite4(s.color)
        || (!qcm_map_layer_active(params.constant_registers[85])
            || (params.constant_registers[85].y&0x40400740u)!=0u
            || (params.constant_registers[85].x & 0x73800u) != 0u)
        || (params.layer_count>1u && qcm_map_layer_active(params.constant_registers[96]) && ((params.constant_registers[96].y&0x40400740u)!=0u
            || (params.constant_registers[96].x & 0x73800u) != 0u))
        || (params.layer_count>2u && qcm_map_layer_active(params.constant_registers[107]) && ((params.constant_registers[107].y&0x40400740u)!=0u
            || (params.constant_registers[107].x & 0x73800u) != 0u))) {return qcm_2f610_reference_invalid();}
    // Own main T81 always uses RAW PRIMARY107/108, including secondary21.
    // Base initial ARGB.A weight is eager, but original base body is forced
    // direct and its heightSide=-1. Keep the real sample and finite guard;
    // do not multiply base attributes by this discarded initial weight.
    precise float gate0 = sample_l0_weight_gate_grad(s.uv,primary_dx,primary_dy).r;
    precise float initial0 = qcm_map_layer_weight(s.color,params.constant_registers[85].x,0u,
        gate0,1.0,0.0,params.constant_registers[86].w,1u);
    if (!qcm_2f610_reference_finite(initial0)) {return qcm_2f610_reference_invalid();}
    precise float4 color0 = ((float4)(1.0));
    precise float4 normal0 = ((float4)(0.0));
    precise float4 emission0 = ((float4)(0.0));
    precise float4 latent0 = ((float4)(0.0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color0=sample_l0_color_grad(uv0,dx0,dy0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal0=sample_l0_normal_grad(uv0,dx0,dy0);}
    if ((params.constant_registers[85].x & 0x74000u) != 0u) {latent0=sample_l0_latent_side_grad(uv0,dx0,dy0);}
    // Original T78 is eager even when its value consumers are neutral.
    // Finite Native validation is an obligation, not a black dummy input.
    if (!qcm_2f610_reference_finite4(color0) || !qcm_2f610_reference_finite4(normal0)
        || !qcm_2f610_reference_finite4(emission0) || !qcm_2f610_reference_finite4(latent0)) {return qcm_2f610_reference_invalid();}
    // This output has no T76/tint or T75/height producer. Active instances
    // raw class. Literal helper arguments stand for an untaken sample only.
    qcm_map_layer raw0 = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[89],color0,normal0,((float4)(1.0)),emission0);
    qcm_map_layer mapped0 = qcm_map_layer_source_frame(raw0,params.constant_registers[85],
        s.normal_transforms[0],0u,params.source_mode);
    // Own1552 uses T67 sampleLevelS11 at BASE mappedUV and referenceLOD0.
    // Preserve localRGB*packedC87.y order and carried min(1,rawT67.A).
    precise float4 media = sample_base_media_level(uv0,0.0);
    if (!qcm_2f610_reference_finite4(media)) {return qcm_2f610_reference_invalid();}
    precise float3 base_emission = media.rgb*qcm_map_layer_packed3(params.constant_registers[87].y);
    precise float original_opacity = min(1.0,media.a);
    qcm_map_layer base_surface = qcm_map_layer_make(mapped0.rgb,mapped0.s,mapped0.g,mapped0.xy,mapped0.o,base_emission);
    qcm_2f610_reference_carrier carrier = qcm_2f610_reference_local(base_surface,params.constant_registers[85],params.constant_registers[87],params.constant_registers[93],original_opacity);
    if (params.layer_count>1u && qcm_map_layer_active(params.constant_registers[96])) {
        // Every actual later T81 is eager before its weight threshold.
        precise float gate1 = sample_l1_weight_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask1 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[96].x,10u)) {mask1=sample_l1_weight_mask_grad(uv1,dx1,dy1).r;}
        // Own selector4 resolves ordinal1/2 -> physicalR/G from ARGB.
        // Common selector5 keeps literal1; bit10 alone reads trueT74.R.
        precise float weight1 = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,
            gate1,mask1,0.0,params.constant_registers[97].w,1u);
        if (!qcm_2f610_reference_finite(weight1)) {return qcm_2f610_reference_invalid();}
        if (weight1>=0.003921568859368563) {
            precise float4 color1 = ((float4)(1.0));
            precise float4 normal1 = ((float4)(0.0));
            precise float4 emission1 = ((float4)(0.0));
            precise float4 latent1 = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[96].x,7u)) {color1=sample_l1_color_grad(uv1,dx1,dy1);}
            if (qcm_map_layer_bit(params.constant_registers[96].x,8u)) {normal1=sample_l1_normal_grad(uv1,dx1,dy1);}
            if (qcm_map_layer_bit(params.constant_registers[96].x,9u)) {emission1=sample_l1_emissive_grad(uv1,dx1,dy1);}
            if ((params.constant_registers[96].x & 0x74000u) != 0u) {latent1=sample_l1_latent_side_grad(uv1,dx1,dy1);}
            // Original T78 is eager even when its value consumers are neutral.
            // Finite Native validation is an obligation, not a black dummy input.
            if (!qcm_2f610_reference_finite4(color1) || !qcm_2f610_reference_finite4(normal1)
                || !qcm_2f610_reference_finite4(emission1) || !qcm_2f610_reference_finite4(latent1)) {return qcm_2f610_reference_invalid();}
            // This output has no T76/tint or T75/height producer. Active instances
            // raw class. Literal helper arguments stand for an untaken sample only.
            qcm_map_layer raw1 = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],
                params.constant_registers[99],params.constant_registers[100],color1,normal1,((float4)(1.0)),emission1);
            qcm_map_layer mapped1 = qcm_map_layer_source_frame(raw1,params.constant_registers[96],
                s.normal_transforms[0],1u,params.source_mode);
            qcm_2f610_reference_carrier current1 = qcm_2f610_reference_local(mapped1,params.constant_registers[96],params.constant_registers[98],params.constant_registers[104],1.0);
            carrier=qcm_2f610_reference_blend(carrier,current1,params.constant_registers[96],weight1);
        }
    }
    if (params.layer_count>2u && qcm_map_layer_active(params.constant_registers[107])) {
        // Every actual later T81 is eager before its weight threshold.
        precise float gate2 = sample_l2_weight_gate_grad(s.uv,primary_dx,primary_dy).r;
        precise float mask2 = 1.0;
        if (qcm_map_layer_bit(params.constant_registers[107].x,10u)) {mask2=sample_l2_weight_mask_grad(uv2,dx2,dy2).r;}
        // Own selector4 resolves ordinal1/2 -> physicalR/G from ARGB.
        // Common selector5 keeps literal1; bit10 alone reads trueT74.R.
        precise float weight2 = qcm_map_layer_weight(s.color,params.constant_registers[107].x,2u,
            gate2,mask2,0.0,params.constant_registers[108].w,1u);
        if (!qcm_2f610_reference_finite(weight2)) {return qcm_2f610_reference_invalid();}
        if (weight2>=0.003921568859368563) {
            precise float4 color2 = ((float4)(1.0));
            precise float4 normal2 = ((float4)(0.0));
            precise float4 emission2 = ((float4)(0.0));
            precise float4 latent2 = ((float4)(0.0));
            if (qcm_map_layer_bit(params.constant_registers[107].x,7u)) {color2=sample_l2_color_grad(uv2,dx2,dy2);}
            if (qcm_map_layer_bit(params.constant_registers[107].x,8u)) {normal2=sample_l2_normal_grad(uv2,dx2,dy2);}
            if (qcm_map_layer_bit(params.constant_registers[107].x,9u)) {emission2=sample_l2_emissive_grad(uv2,dx2,dy2);}
            if ((params.constant_registers[107].x & 0x74000u) != 0u) {latent2=sample_l2_latent_side_grad(uv2,dx2,dy2);}
            // Original T78 is eager even when its value consumers are neutral.
            // Finite Native validation is an obligation, not a black dummy input.
            if (!qcm_2f610_reference_finite4(color2) || !qcm_2f610_reference_finite4(normal2)
                || !qcm_2f610_reference_finite4(emission2) || !qcm_2f610_reference_finite4(latent2)) {return qcm_2f610_reference_invalid();}
            // This output has no T76/tint or T75/height producer. Active instances
            // raw class. Literal helper arguments stand for an untaken sample only.
            qcm_map_layer raw2 = qcm_map_layer_local(params.constant_registers[107],params.constant_registers[108],params.constant_registers[109],
                params.constant_registers[110],params.constant_registers[111],color2,normal2,((float4)(1.0)),emission2);
            qcm_map_layer mapped2 = qcm_map_layer_source_frame(raw2,params.constant_registers[107],
                s.normal_transforms[0],2u,params.source_mode);
            qcm_2f610_reference_carrier current2 = qcm_2f610_reference_local(mapped2,params.constant_registers[107],params.constant_registers[109],params.constant_registers[115],1.0);
            carrier=qcm_2f610_reference_blend(carrier,current2,params.constant_registers[107],weight2);
        }
    }
    if ((params.constant_registers[8].y & 6u)==6u) {
        // Own2437 live prefixT5/S11 sample at rawPRIMARY, exactly2 sources.
        // Ordinary cached classification263=0 selects no final T5 mixture,
        // independently from weather/media. Do not erase its Native duty.
        precise float4 prefix_value = sample_prefix_t5_grad(s.uv,primary_dx,primary_dy);
        if (!qcm_2f610_reference_finite4(prefix_value)) {return qcm_2f610_reference_invalid();}
    }
    if (!qcm_2f610_reference_finite_carrier(carrier)) {return qcm_2f610_reference_invalid();}
    return carrier;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_2f610_reference_carrier c = map_2f610_reference_project(s);
    return qcm_2f610_reference_attributes(s,c,params.constant_registers[8]);
}

EngineFragmentOutput map_2f610_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    qcm_2f610_reference_carrier c = map_2f610_reference_project(s);
    SurfaceLitAttributes a = qcm_2f610_reference_attributes(s,c,params.constant_registers[8]);
    precise float view_mode = frame.environment.w;
    precise float3 color = ((float3)(0.0));
    if (view_mode>=1.0 && view_mode<=6.0) {
        // Authored material debug service, not original native MRT outputs.
        color=engine_debug(s,a,view_mode);
    } else {
        color=qcm_2f610_reference_shade(s,a,c.opacity);
    }
    // Shared frame target conversion/tonemap follows this HDR point;
    // material opacity was applied once before selection highlight.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}