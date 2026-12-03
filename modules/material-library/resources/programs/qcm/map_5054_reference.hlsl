// Exact program IO and complete value records.

qcm_5054_source_record ps5054_reference_record(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput ps5054_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace);
// Own PS5054 finite reference entry, not PS93/A05 whole-entry reuse.
// All original count1/2 use genuine physical source ARGB [A,R,G,B].
qcm_5054_source_record ps5054_reference_record(Surface s) {
    precise float2 uv0 = qcm_map_layer_uv(s.uv,qcm_5054_reference_uv_transform(params.constant_registers[85]),
        params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],0.0);
    precise float2 dx0 = ddx_fine(uv0);precise float2 dy0 = ddy_fine(uv0);
    precise float2 uv1 = qcm_map_layer_uv(s.uv,qcm_5054_reference_uv_transform(params.constant_registers[96]),
        params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],0.0);
    precise float2 dx1 = ddx_fine(uv1);precise float2 dy1 = ddy_fine(uv1);
    precise float2 dx_primary = ddx_fine(s.uv);precise float2 dy_primary = ddy_fine(s.uv);
    precise float4 color0 = sample_l0_color_grad(uv0,dx0,dy0);
    precise float4 normal0 = sample_l0_normal_grad(uv0,dx0,dy0);
    precise float4 emissive0 = sample_l0_emissive_grad(uv0,dx0,dy0);
    precise float4 ready0 = sample_l0_ready_grad(uv0,dx0,dy0);
    precise float4 packed0 = sample_l0_packed_grad(uv0,dx0,dy0);
    precise float4 gate0 = sample_l0_gate_grad(s.uv,dx_primary,dy_primary);
    precise float4 color1 = sample_l1_color_grad(uv1,dx1,dy1);
    precise float4 normal1 = sample_l1_normal_grad(uv1,dx1,dy1);
    precise float4 emissive1 = sample_l1_emissive_grad(uv1,dx1,dy1);
    precise float4 ready1 = sample_l1_ready_grad(uv1,dx1,dy1);
    precise float4 packed1 = sample_l1_packed_grad(uv1,dx1,dy1);
    precise float4 gate1 = sample_l1_gate_grad(s.uv,dx_primary,dy_primary);
    // Derivatives and samples precede pixel-dependent laterweight control.
    // Only exact class-active roles are required; inactive ordinal/roles have
    // declared generic fallback textures, not invented original source inputs.
    precise float4 mask = sample_l0_mask_grad(uv0,dx0,dy0);
    precise float4 weather = sample_weather_mask_grad(s.uv,dx_primary,dy_primary);
    // NoWeather substitutes source629/time leaves. Real prefixT5 eager
    // binding is still required by the source rule, never considered missing.
    qcm_map_layer local0 = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[89],color0,normal0,((float4)(1.0)),emissive0);
    precise float weight0 = qcm_map_layer_weight(s.color,params.constant_registers[85].x,0u,gate0.r,
        mask.r,1.0,params.constant_registers[86].w,1u);
    qcm_5054_extra extra0 = qcm_5054_reference_extra(local0,params.constant_registers[85],params.constant_registers[86],
        params.constant_registers[87],params.constant_registers[90],params.constant_registers[93],ready0,packed0,params.constant_registers[8]);
    qcm_map_layer local1 = qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],
        params.constant_registers[99],params.constant_registers[100],color1,normal1,((float4)(1.0)),emissive1);
    precise float weight1 = qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate1.r,
        1.0,1.0,params.constant_registers[97].w,1u);
    qcm_5054_extra extra1 = qcm_5054_reference_extra(local1,params.constant_registers[96],params.constant_registers[97],
        params.constant_registers[98],params.constant_registers[101],params.constant_registers[104],ready1,packed1,params.constant_registers[8]);
    // Original483 base initializes even with weight below1/255. Only
    // later original989 uses the threshold; basew remains independent.
    qcm_5054_source_record r = qcm_5054_source_record_make(local0,extra0.ready,extra0.mfp,
        extra0.thickness,extra0.side,weight0);
    if (params.layer_count==2u && qcm_map_layer_active(params.constant_registers[96])
        && weight1>=0.003921568859368563) {
        r.local=qcm_map_layer_blend(r.local,local1,params.constant_registers[96].x,weight1);
        r=qcm_5054_reference_extra_blend(r,extra1,params.constant_registers[96],weight1);
    }
    // Authored finite guard stays with its local weather sample.
    if (!qcm_5054_reference_finite(weather.r)) {discard;}
    return r;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_5054_reference_attributes(s,ps5054_reference_record(s),params.constant_registers[8]);
}
EngineFragmentOutput ps5054_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace) {
    Surface s = engine_surface(input,front);
    qcm_5054_source_record r = ps5054_reference_record(s);
    SurfaceLitAttributes a = qcm_5054_reference_attributes(s,r,params.constant_registers[8]);
    qcm_5054_post post = qcm_5054_reference_post(r,surface_lit_diffuse(a),params.constant_registers[8]);
    precise float3 rgb = qcm_5054_reference_shade(s,qcm_5054_reference_record_make(a,r.base_weight,post.ready,post.mfp,params.constant_registers[8]));
    if ((params.layer_count!=1u&&params.layer_count!=2u)
        ||params.reference_frame_neutral!=1.0||params.reference_no_scene_overlay!=1.0
        ||params.reference_no_scene_material!=1.0||params.reference_no_weather!=1.0
        ||params.reference_no_screen_composite!=1.0||params.reference_illumination_neutral!=1.0
        ||params.reference_no_fog!=1.0||!qcm_map_layer_active(params.constant_registers[85])
        ||!qcm_5054_reference_finite3(rgb)||!qcm_5054_reference_finite3(post.ready)
        ||!qcm_5054_reference_finite3(post.mfp)||!qcm_5054_reference_finite3(r.side.rgb)
        ||!qcm_5054_reference_finite(r.thickness)||!qcm_5054_reference_finite(r.base_weight)) {discard;}
    // weather.r was checked within ps5054_reference_record.
    // Source22109..12 and real main discard at L24957 are preserved.
    // Only authoredNoFrame+finiteRGB proves this threshold always passes.
    if (max(max(rgb.x,max(rgb.y,rgb.z)),1.0)<=0.00006103515625) {discard;}
    precise float mode = frame.environment.w;
    precise float3 output = rgb;
    if (mode>=1.0&&mode<=6.0) {output=engine_debug(s,a,mode);}
    return EngineFragmentOutput_make(float4(engine_highlight(output), 1.0),0xffffffffu);
}