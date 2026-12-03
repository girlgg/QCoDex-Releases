// Exact program IO and complete value records.

qcm_986b_reference_carrier map_986b_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput map_986b_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace);
// Own source count1 only. Eight fixed Native slots, no whole donor entry.
// Actual implicit native sample LOD/9&11 samplers remain unknown. Every
// required role uses explicit native-view level0 with authored repeat/linear.
qcm_986b_reference_carrier map_986b_reference_project(Surface s) {
    precise float2 uv = qcm_map_layer_uv(s.uv,params.l0_uv,params.constant_registers[85],
        params.constant_registers[86],params.constant_registers[89],params.l0_atlas_phase);
    // All derivatives precede sample-dependent guards. This is the original
    // input geometric normal, not the sampled or normalized material normal.
    // Its source frame normalization and fixed pixelScale0 are reference.
    precise float3 geometric_normal = normalize(s.world_normal);
    precise float3 coarse_dx = ddx_coarse(geometric_normal);
    precise float3 coarse_dy = ddy_coarse(geometric_normal);
    if (!qcm_map_layer_active(params.constant_registers[85])
        ||!qcm_986b_reference_finite4(s.color)
        ||!qcm_986b_reference_finite3(s.view_dir)
        ||!qcm_986b_reference_finite3(geometric_normal)
        ||!qcm_986b_reference_finite3(coarse_dx)||!qcm_986b_reference_finite3(coarse_dy)) {
        return qcm_986b_reference_invalid();
    }
    // OwnT81 rawPRIMARY eager before any local weight/zero-opacity branch.
    precise float gate = sample_l0_weight_gate_level(s.uv,0.0).r;
    precise float mask = 1.0;
    if (qcm_map_layer_bit(params.constant_registers[85].x,10u)) {
        mask=sample_l0_weight_mask_level(uv,0.0).r;
    }
    // Truecount1 still consumes physicalA via original selector4/ordinal0.
    precise float opacity = qcm_map_layer_weight(s.color,params.constant_registers[85].x,0u,
        gate,mask,0.0,params.constant_registers[86].w,1u);
    precise float4 color = ((float4)(1.0));
    precise float4 normal = ((float4)(0.0));
    precise float4 thickness = ((float4)(0.0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,7u)) {color=sample_l0_color_level(uv,0.0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,8u)) {normal=sample_l0_normal_level(uv,0.0);}
    if ((params.constant_registers[85].x&475136u)!=0u) {thickness=sample_l0_thickness_level(uv,0.0);}
    precise float4 emission = ((float4)(0.0));
    precise float4 tint = ((float4)(1.0));
    precise float4 ready_sample = ((float4)(0.0));
    if (qcm_map_layer_bit(params.constant_registers[85].x,9u)) {emission=sample_l0_emissive_level(uv,0.0);}
    if (qcm_map_layer_bit(params.constant_registers[85].x,12u)) {tint=sample_l0_tint_level(uv,0.0);}
    if (qcm_map_layer_bit(params.constant_registers[8].y,22u)&&qcm_map_layer_bit(params.constant_registers[85].x,13u)) {ready_sample=sample_l0_ready_level(uv,0.0);}
    if (!qcm_986b_reference_finite(opacity)||opacity<0.0||opacity>1.0
        ||!qcm_986b_reference_finite4(color)||!qcm_986b_reference_finite4(normal)
        ||!qcm_986b_reference_finite4(thickness)||!qcm_986b_reference_finite4(emission)
        ||!qcm_986b_reference_finite4(tint)||!qcm_986b_reference_finite4(ready_sample)) {
        return qcm_986b_reference_invalid();
    }
    // Pure local/UV numeric cuts only. Own rawE gains1 under reference.
    qcm_map_layer raw = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[89],color,normal,tint,emission);
    precise float filtered_g = qcm_986b_reference_filtered_g(raw.g,geometric_normal,
        coarse_dx,coarse_dy,0.0);
    qcm_map_layer surface = qcm_map_layer_make(raw.rgb,raw.s,filtered_g,raw.xy,raw.o,raw.e);
    precise float3 ready = qcm_986b_reference_ready(params.constant_registers[85],params.constant_registers[8],
        params.constant_registers[87],ready_sample,thickness);
    qcm_986b_reference_carrier c = qcm_986b_reference_local(surface,ready,opacity,params.constant_registers[85],
        params.constant_registers[87],params.constant_registers[93]);
    if (!qcm_986b_reference_finite3(surface.rgb)||!qcm_986b_reference_finite(surface.s)
        ||!qcm_986b_reference_finite(surface.g)||!qcm_986b_reference_finite3(surface.e)
        ||!qcm_986b_reference_finite3(ready)||!qcm_986b_reference_finite3(c.side.rgb)) {
        return qcm_986b_reference_invalid();
    }
    return c;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_986b_reference_attributes(s,map_986b_reference_project(s),params.constant_registers[8]);
}

EngineFragmentOutput map_986b_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    qcm_986b_reference_carrier c = map_986b_reference_project(s);
    if (!c.valid) {discard;}
    SurfaceLitAttributes a = qcm_986b_reference_attributes(s,c,params.constant_registers[8]);
    precise float3 hdr = qcm_986b_reference_shade(s,a,c.opacity);
    precise float3 visibility = qcm_986b_reference_visibility(s,a,c,params.constant_registers[8]);
    precise float3 loss = qcm_986b_reference_loss(visibility,c.opacity);
    if (!qcm_986b_reference_finite3(hdr)||!qcm_986b_reference_finite3(loss)) {discard;}
    // Own late21114: max(capped weightedRGB,RT1loss)>2^-14. Finite preview
    // excludes native unorderedNaN. Opaque prepass does not remove this gate.
    precise float threshold = max(max(hdr.x,max(hdr.y,hdr.z)),max(loss.x,max(loss.y,loss.z)));
    if (!(threshold>0.00006103515625)) {discard;}
    precise float3 color = hdr;
    precise float view_mode = frame.environment.w;
    if (view_mode>=1.0&&view_mode<=6.0) {
        // Engine debug representation is authored; retained original main
        // visibility/discard was evaluated independently before this branch.
        color=engine_debug(s,a,view_mode);
    }
    // Ready is never injected into emission/background/back irradiance here.
    // Native dual-RT destination transmission is a declared semantic_unknown.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}