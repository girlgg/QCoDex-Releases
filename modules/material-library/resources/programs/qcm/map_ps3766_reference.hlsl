// Exact program IO and complete value records.

qcm_ps3766_reference_varyings map_ps3766_reference_vertex(qcm_ps3766_reference_input input);
bool map_ps3766_reference_policy();
qcm_ps3766_reference_carrier map_ps3766_reference_invalid();
qcm_ps3766_reference_carrier map_ps3766_reference_project(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
EngineFragmentOutput map_ps3766_reference_fragment(qcm_ps3766_reference_varyings input, bool front : SV_IsFrontFace);
float4 map_ps3766_reference_wire(qcm_ps3766_reference_varyings input) : SV_Target0;
// Native single-layer scattering and independent coverage preparation.
// Current packet operands and packed-Q geometry use the shared provider.
// Reference lighting, runtime table, pose, coverage sample-pattern and fastFP
// policies are authored choices; this is not an original GPU pipeline clone.

qcm_ps3766_reference_varyings map_ps3766_reference_vertex(qcm_ps3766_reference_input input) {
    return qcm_ps3766_reference_vertex(input,params.constant_registers[85],params.l0_uv);
}
bool map_ps3766_reference_policy() {
    return params.layer_count==1u&&params.source_mode==0u&&params.face_policy==1u
        &&params.reference_frame_policy==1u&&params.reference_no_screen_policy==1u
        &&params.reference_no_weather_policy==1u&&params.reference_scene_table_policy==1u
        &&params.reference_pre_distance_policy==1u&&params.reference_coverage_policy==1u
        &&params.reference_lighting_lut_policy==1u&&params.reference_fp_policy==1u
        &&params.reference_no_media_policy==1u&&params.reference_no_glint_policy==1u
        &&qcm_ps3766_reference_finite(params.l0_atlas_phase);
}
qcm_ps3766_reference_carrier map_ps3766_reference_invalid() {
    return qcm_ps3766_reference_carrier_make(qcm_map_layer_make(float3(1, 0, 1),0.04,0.5,
        ((float2)(0)),1.0,((float3)(0))),((float3)(0)),((float3)(0.04)),((float3)(0)),
        0.003921568859368563,((float3)(0)),SurfaceLitSide_make(((float3)(0)),0,0,0,0,true),float3(0, 0, 1),false);
}
qcm_ps3766_reference_carrier map_ps3766_reference_project(Surface s) {
    // Main sample-qualified primary UV is not the prepass centre UV. Shared
    // shared UV helper preserves native stage order and current coefficients.
    precise float2 uv = qcm_map_layer_uv(s.uv,params.l0_uv,params.constant_registers[85],params.constant_registers[86],
        params.constant_registers[89],params.l0_atlas_phase);
    precise float2 dx = ddx_fine(uv);precise float2 dy = ddy_fine(uv);
    precise float2 raw_dx = ddx_fine(s.uv);precise float2 raw_dy = ddy_fine(s.uv);
    precise float4 color = sample_l0_color_grad(uv,dx,dy);
    precise float4 normal = sample_l0_normal_grad(uv,dx,dy);
    precise float4 mfp = sample_l0_mfp_side_grad(uv,dx,dy);
    precise float4 tint = ((float4)(1));
    if ((params.constant_registers[85].x&4096u)!=0u) {tint=sample_l0_tint_mask_grad(uv,dx,dy);}
    // Base selector4 ordinal0 is literal1; no packedalpha used. Preserve the
    // eager T81 gate and own weather's outside-loop T74 mip0 read as real
    // finite Native input duties, even though no blend consumes baseweight.
    precise float4 gate = sample_l0_gate_grad(s.uv,raw_dx,raw_dy);
    precise float4 weather_mask = sample_l0_coverage_level(s.uv,0.0);
    if (!map_ps3766_reference_policy()||!qcm_ps3766_reference_uv_domain(uv)
        ||!qcm_ps3766_reference_finite4(color)||!qcm_ps3766_reference_finite4(normal)
        ||!qcm_ps3766_reference_finite4(mfp)||!qcm_ps3766_reference_finite4(tint)
        ||!qcm_ps3766_reference_finite4(gate)||!qcm_ps3766_reference_finite4(weather_mask)) {
        return map_ps3766_reference_invalid();
    }
    // The output contract has no emission operation. No texture73 is read;
    // emission/tint dummy values exist only for an untaken original branch.
    qcm_map_layer local = qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[88],params.constant_registers[89],color,normal,tint,((float4)(0)));
    return qcm_ps3766_reference_carrier_make(s,local,params.constant_registers[85],mfp,params.constant_registers[86],params.constant_registers[87],
        params.constant_registers[93],params.constant_registers[8]);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_ps3766_reference_attributes(map_ps3766_reference_project(s));
}
uint evaluate_coverage(Surface s) {
    // Own f84f prePS uses cf20 preVS centre-interpolated static UV. Center
    // half2 is applied AFTER that VS, not main sampleUV's stage transform.
    // Actual scalar unitDistance1 replaces only uncaptured pre fade writer.
    precise float2 pre = s.material_values[2].xy;
    precise float2 center = float2(f16tof32((params.constant_registers[89].w) & 65535u), f16tof32((params.constant_registers[89].w) >> 16u));
    precise float2 uv = pre;
    if (any(center!=((float2)(1)))) {uv=(pre-((float2)(0.5)))*center+((float2)(0.5));}
    // Native pre %118..148 uses the current dimensions/phase after centre.
    // Time zero removes finite rates; the authored phase is still live.
    uv=qcm_map_layer_atlas_uv(uv,params.constant_registers[86],params.l0_atlas_phase);
    uv=select(qcm_map_layer_bit(params.constant_registers[85].y,30u), saturate(uv), uv);
    precise float2 dx = ddx_fine(uv);precise float2 dy = ddy_fine(uv);
    // Reference CB2 derivative-scale and width multipliers are finite1.
    precise float width = sqrt(max(dot(dx,dx),dot(dy,dy)));
    uint mask = 0u;
    for(uint i = 0u;i<4u;i+=1u) {
        precise float2 offset = engine_sample_offset(4u,i);
        precise float2 first = uv+offset.x*dx;
        precise float2 sample_uv = first+offset.y*dy;
        precise float red = sample_l0_coverage_grad(sample_uv,dx,dy).r;
        precise float coverage_smooth = qcm_ps3766_reference_coverage_q(red,width);
        // NoDither reference: own CB39.w0 literal128/255, strict greater.
        if (coverage_smooth>0.501960813999176) {mask|=1u<<i;}
    }
    if (!map_ps3766_reference_policy()||s.material_values[2].w!=1.0
        ||!qcm_ps3766_reference_uv_domain(uv)||!qcm_ps3766_reference_finite(width)) {return 0u;}
    uint samples = max(frame.light_count.z,1u);
    if (samples==4u) {return mask;}
    // Explicit actualMSAA1 mask visibility approximation. No claim that
    // native CB2[11] pattern equals the engine's declared4 pattern.
    if (samples==1u) {return select(mask!=0u, 0xffffffffu, 0u);}
    return 0u;
}
EngineFragmentOutput map_ps3766_reference_fragment(qcm_ps3766_reference_varyings input, bool front : SV_IsFrontFace) {
    Surface s = qcm_ps3766_reference_surface(input,front);
    // Material and centre-UV derivatives run before discard/visibility.
    qcm_ps3766_reference_carrier c = map_ps3766_reference_project(s);
    uint coverage = evaluate_coverage(s);
    if (coverage==0u) {discard;}
    SurfaceLitAttributes a = qcm_ps3766_reference_attributes(c);
    precise float view_mode = frame.environment.w;
    precise float3 color = ((float3)(0));
    if (view_mode>=1.0&&view_mode<=6.0) {color=engine_debug(s,a,view_mode);}
    else {color=qcm_ps3766_reference_shade(s,c);}
    // Original own projection is opaque coverage1/trans0. Selection is once,
    // after the live bucket/cap composition and before engine HDR tonemap.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),coverage);
}
float4 map_ps3766_reference_wire(qcm_ps3766_reference_varyings input) : SV_Target0 {
    // Existing wire policy is independent of original auxiliary normal/TRIID
    // MRTs, which this scene preview does not claim to reconstruct.
    return float4(0.20, 0.23, 0.28, 1.0);
}