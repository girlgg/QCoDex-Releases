// Exact program IO and complete value records.

bool onea0_reference_policy();
qcm_onea0_local onea0_reference_project(Surface s);
qcm_onea0_coverage_record onea0_coverage_samples(Surface s);
uint onea0_reference_coverage(Surface s);
SurfaceLitAttributes onea0_debug_attributes(Surface s, qcm_onea0_local c);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput onea0_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace);
float4 onea0_reference_wire(VertexOutput input) : SV_Target0;
// Own 1a0 single-layer reference projection; paired native pre/main remain gated.
bool onea0_reference_policy() {
    return params.reference_clock==0.0&&params.reference_exposure==1.0
        &&params.reference_shader_flags==0u&&params.reference_profile_z==0.0
        &&params.reference_profile_word0==0u&&params.reference_volume_flags==0u
        &&params.reference_scattering==0u&&params.reference_blue_noise==0.0
        &&params.reference_derivative_scale==1.0&&params.reference_pixel_scale==1.0
        &&all(params.reference_dirt_controls==((float4)(0.0)))
        &&params.reference_sampling==1u&&params.reference_coverage==1u
        &&params.reference_lighting==1u&&params.reference_pose==1u&&qcm_onea0_source_domain();
}
qcm_onea0_local onea0_reference_project(Surface s) {
    precise float2 uv = qcm_onea0_uv(s.uv);precise float2 dx = ddx_fine(uv);precise float2 dy = ddy_fine(uv);
    precise float4 color = sample_color_grad(uv,dx,dy);precise float4 normal = sample_normal_grad(uv,dx,dy);
    // All24 eager actual T78 reads remain, even original zero-phi local fields.
    precise float4 compound = sample_compound_grad(uv,dx,dy);
    precise float2 primary_dx = ddx_fine(s.uv);precise float2 primary_dy = ddy_fine(s.uv);
    precise float gate = sample_gate_grad(s.uv,primary_dx,primary_dy).r*qcm_onea0_source_color().r;
    precise float mask = 1.0;precise float height = -1.0;
    if (qcm_onea0_bit(params.constant_registers[85].x,12u)) {mask=sample_tint_mask_grad(uv,dx,dy).r;}
    if (qcm_onea0_bit(params.constant_registers[85].x,11u)) {height=qcm_onea0_height(sample_height_grad(uv,dx,dy).r);}
    qcm_onea0_local c = qcm_onea0_local_decode(color,normal,mask,compound,height,gate);
    c.valid=onea0_reference_policy()&&qcm_onea0_finite2(uv)&&qcm_onea0_finite4(color)&&qcm_onea0_finite4(normal)
        &&qcm_onea0_finite4(compound)&&qcm_onea0_finite(gate)&&qcm_onea0_finite(mask)&&qcm_onea0_finite(height);
    return c;
}
qcm_onea0_coverage_record onea0_coverage_samples(Surface s) {
    uint count = max(frame.light_count.z,1u);
    if (count!=1u&&count!=2u&&count!=4u) {return qcm_onea0_coverage_record_make(0u,0.0,false);}
    precise float2 uv = qcm_onea0_uv(s.uv);precise float2 dx = ddx_fine(uv)*params.reference_derivative_scale;precise float2 dy = ddy_fine(uv)*params.reference_derivative_scale;
    // Own1a0CoverageReference exact declared preview offsets. Native packed
    // CB2[7].w pattern/blue noise/MRT primitive packing remain unknown.
    float2 four[4] = {float2(-0.125, -0.375), float2(0.375, -0.125), float2(-0.375, 0.125), float2(0.125, 0.375)};
    float2 two[2] = {float2(-0.25, -0.25), float2(0.25, 0.25)};
    uint mask = 0u;precise float minimum = 1.0;bool valid = true;
    for(uint k = 0u;k<4u;k+=1u) {
        precise float2 offset = ((float2)(0.0));
        if (count==4u) {offset=four[k];}else if (count==2u) {offset=two[k&1u];}
        precise float2 sample_uv = uv+dx*offset.x+dy*offset.y;
        precise float covered = sample_coverage_grad(sample_uv,dx,dy).r*qcm_onea0_source_color().a;
        minimum=min(minimum,covered);valid=valid&&qcm_onea0_finite(covered);
        // Original source default comparison is strictly >128/255.
        if (covered>asfloat(0x3f008081u)&&k<count) {mask|=1u<<k;}
    }
    return qcm_onea0_coverage_record_make(mask,minimum,valid);
}
uint onea0_reference_coverage(Surface s) {return onea0_coverage_samples(s).mask;}
SurfaceLitAttributes onea0_debug_attributes(Surface s, qcm_onea0_local c) {
    // Shared type is only the frozen debug service, never common engine_shade.
    return SurfaceLitAttributes_make(c.rgb,c.s,c.g,qcm_onea0_world_normal(s,c),true,c.ao,c.emission,1.0,((float3)(0.0)),1.0,
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float4)(0.0)),float4(c.f0, 1.0),
        SurfaceLitSide_make(c.latent_side,c.compound_shape,c.compound_back,0.0,0.0,false));
}
SurfaceLitAttributes evaluate_material(Surface s) {return onea0_debug_attributes(s,onea0_reference_project(s));}
EngineFragmentOutput onea0_reference_fragment(VertexOutput input, bool front : SV_IsFrontFace) {
    Surface s = engine_surface(input,front);qcm_onea0_local c = onea0_reference_project(s);qcm_onea0_coverage_record coverage = onea0_coverage_samples(s);
    if (!qcm_onea0_carrier_finite(c)||!coverage.valid) {return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);}
    if (coverage.mask==0u) {discard;}
    precise float3 n = qcm_onea0_world_normal(s,c);precise float roughness = qcm_onea0_filtered_roughness(s,c);
    qcm_onea0_ds ds = qcm_onea0_reference_ds(s,c,n,roughness);precise float3 hdr = qcm_onea0_ordinary_projection(c,ds)*params.reference_exposure;
    precise float mode = frame.environment.w;
    if (mode>=1.0&&mode<=6.0) {hdr=engine_debug(s,onea0_debug_attributes(s,c),mode);}
    if (!qcm_onea0_finite3(n)||!qcm_onea0_finite(roughness)||!qcm_onea0_finite3(ds.d)||!qcm_onea0_finite3(ds.s)||!qcm_onea0_finite3(hdr)) {
        return EngineFragmentOutput_make(float4(1.0, 0.0, 1.0, 1.0),0xffffffffu);
    }
    // Own ordinary RT0 RGB projection. No donor alpha-loss/coverage threshold.
    return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),coverage.mask);
}
float4 onea0_reference_wire(VertexOutput input) : SV_Target0 {
    return float4(engine_highlight(((float3)(0.08+0.15*abs(normalize(input.world_normal).z)))), 1.0);
}