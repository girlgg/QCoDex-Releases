// Material-local layer outputs with an explicit authored instance context.
// The provider qualifies primary UV, no atlas/parallax/film, and the native
// execution layout. Global side/lighting outputs are outside this preview.
qcm_F323Uv local_layer_uv(uint4 words, uint4 r89, float2 uv) {
    if ((words.y & 0x01000000u) != 0u && (params.preview_instance_flags & 4u) != 0u) {
        words.w = f32tof16(params.preview_instance_uv_offset.x)
            | (f32tof16(params.preview_instance_uv_offset.y) << 16u);
    }
    // Only the shared file UV algebra is used; its other instance layout is disabled.
    return qcm_f323_uv(words, r89, uv, 0u, 0u);
}

SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (!engine_source_record_validated() || params.layer_count < 2u || params.layer_count > 3u) { return a; }
    uint4 words[3] = {params.l0_words, params.l1_words, params.l2_words};
    uint4 r86[3] = {params.l0_r86, params.l1_r86, params.l2_r86};
    uint4 r87[3] = {params.l0_r87, params.l1_r87, params.l2_r87};
    uint4 r88[3] = {params.l0_r88, params.l1_r88, params.l2_r88};
    uint4 r89[3] = {params.l0_r89, params.l1_r89, params.l2_r89};
    qcm_F323Layer accumulated = (qcm_F323Layer)0;
    bool base = false;
    bool valid = true;
    for (uint k = 0u; k < params.layer_count; ++k) {
        // Native gate evaluation precedes the execution test. Its descriptor is
        // validated even when the result has no output consumer.
        float gate = 1.0;
        bool gate_resident = false;
        if (k == 0u) { gate = sample_l0_gate(s.uv).r; gate_resident = engine_l0_gate_is_resident(); }
        else if (k == 1u) { gate = sample_l1_gate(s.uv).r; gate_resident = engine_l1_gate_is_resident(); }
        else { gate = sample_l2_gate(s.uv).r; gate_resident = engine_l2_gate_is_resident(); }
        uint4 w = words[k];
        if ((w.y & 0x1000u) == 0u) { continue; }
        uint flags = w.x;
        bool colour = (flags & 128u) != 0u;
        bool auxiliary = k == 0u || ((flags >> 2u) & 3u) != 3u;
        bool normal_on = (flags & 256u) != 0u && auxiliary
            && (k == 0u || (flags & 0x0e000000u) != 0u);
        bool tint_mask_on = colour && (flags & 4096u) != 0u;
        bool mask_on = k > 0u && (flags & 1024u) != 0u;
        qcm_F323Uv uv = local_layer_uv(w,r89[k],s.uv);
        valid = valid && uv.valid;
        float4 c = float4(1.0,1.0,1.0,1.0);
        float4 n = float4(0.0,0.5,1.0,0.5);
        float4 t = float4(1.0,1.0,1.0,1.0);
        float mask = 1.0;
        if (k == 0u) {
            if (colour) { c=sample_l0_color(uv.value); valid=valid&&engine_l0_color_is_resident(); }
            if (normal_on) { n=sample_l0_normal(uv.value); valid=valid&&engine_l0_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l0_tint_mask(uv.value); valid=valid&&engine_l0_tint_mask_is_resident(); }
        } else if (k == 1u) {
            if (colour) { c=sample_l1_color(uv.value); valid=valid&&engine_l1_color_is_resident(); }
            if (normal_on) { n=sample_l1_normal(uv.value); valid=valid&&engine_l1_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l1_tint_mask(uv.value); valid=valid&&engine_l1_tint_mask_is_resident(); }
            if (mask_on) { mask=sample_l1_mask(uv.value).r; valid=valid&&engine_l1_mask_is_resident(); }
        } else {
            if (colour) { c=sample_l2_color(uv.value); valid=valid&&engine_l2_color_is_resident(); }
            if (normal_on) { n=sample_l2_normal(uv.value); valid=valid&&engine_l2_normal_is_resident(); }
            if (tint_mask_on) { t=sample_l2_tint_mask(uv.value); valid=valid&&engine_l2_tint_mask_is_resident(); }
            if (mask_on) { mask=sample_l2_mask(uv.value).r; valid=valid&&engine_l2_mask_is_resident(); }
        }
        float3 tint = float3(qcm_f323_byte(r88[k].x,0u),qcm_f323_byte(r88[k].x,1u),qcm_f323_byte(r88[k].x,2u));
        // The remap leaf consumes raw R88 tint. Only the other colour leaves
        // consume the instance-selected tint (CA colour program SSA1913/1940).
        if ((flags & 0x20000000u) == 0u && (w.y & 0x00800000u) != 0u
            && (params.preview_instance_flags & 8u) != 0u) { tint=params.preview_instance_tint; }
        qcm_F323Layer current = qcm_f323_layer_local(w,r86[k],r87[k],r88[k],r89[k],tint,c,n,t,float4(0.0,0.0,0.0,0.0),k==0u);
        valid = valid && qcm_f323_layer_valid(current);
        if (k == 0u) { accumulated=current; base=true; }
        else {
            float weight=qcm_lay_layer_weight(s,flags,k,gate,mask);
            valid=valid&&gate_resident&&qcm_f323_finite(gate)&&qcm_f323_finite(mask)&&qcm_f323_finite(weight);
            accumulated=qcm_f323_layer_blend_all(accumulated,current,flags,weight);
        }
    }
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
        s.world_tangent.w,s.front_facing,params.prefix.y,accumulated.xy);
    a.material_valid=valid&&base&&qcm_f323_layer_valid(accumulated)&&normal.computed==1u&&normal.issues==0u;
    if (a.material_valid) {
        a.albedo=accumulated.rgb;
        a.reflectance=accumulated.s;
        a.smoothness=accumulated.g;
        a.occlusion=accumulated.o;
        a.normal=normal.value;
    }
    a.emissive=float3(0.0,0.0,0.0);
    a.opacity=1.0;
    a.coverage=1.0;
    a.transmittance=float3(0.0,0.0,0.0);
    if (params.source_rgb_reflectance != 0u) {
        surface_lit_rgb_reflectance(a);
    }
    surface_lit_native_local_inputs(a, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return a;
}
