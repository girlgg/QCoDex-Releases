// Complete value records and forward-used function declarations.
struct F586SCollected { qcm_F586MResult result; float4 prefix_r5; };
struct F586SAssetGates { qcm_F586MGate gate_tex; qcm_F586MGate colour; qcm_F586MGate normal; qcm_F586MGate side; };
struct SkinF586MSampleAddress {
    uint issues; uint2 pixel; uint2 grid; uint word; bool eligible;
};
struct SkinF586MMrtOutput {
    float3 specular : SV_Target0;
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
uint file_f586s_raw_ready();
uint file_f586s_brdf_ready();
uint file_f586_h_ready();
uint file_f586s_noise_ready();
uint file_f586s_r5_ready();
uint4 file_f586s_assets_l0();
uint file_f586s_sg_angular_ready();
uint file_f586s_sg_roughness_ready();
F586SCollected F586SCollected_make(qcm_F586MResult result, float4 prefix_r5);
F586SAssetGates F586SAssetGates_make(qcm_F586MGate gate_tex, qcm_F586MGate colour, qcm_F586MGate normal, qcm_F586MGate side);
qcm_F586MSample f586s_sample_endpoint(float4 value, qcm_F586MGate asset, qcm_F586MGate sampling, qcm_F586MGate sampler_gate_value, qcm_F586MGate quad, uint resource_id, uint offset, uint k, uint sampler_register, float2 uv);
F586SCollected f586s_collect(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count, F586SAssetGates assets[3], qcm_F586MGate sampling, qcm_F586MGate sampler9, qcm_F586MGate sampler11, qcm_F586MGate quad, qcm_F586MWord raw_r8_y);
qcm_F586PGate f586s_pg(uint4 t);
qcm_F586MGate f586s_mg(uint4 t);
qcm_F586MGate f586s_asset(uint v);
F586SAttributes f586s_evaluate_own(Surface s);
F586SAttributes evaluate_material(Surface s);
SkinF586MSampleAddress f586s_sss_replay_address(Surface s);
qcm_F586ProbeEnergy f586s_packet_gate_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, uint t31_packet_issue, float4 t31_rgba, qcm_F586PVec3 t32_rgb);
qcm_F586ProbeEnergy f586s_packet_gate_sample_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_F586PGate t31_gate, qcm_F586PGate t32_gate);
qcm_F586PostReflection f586s_probe_reflection(Surface s, qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_F586PostAttenuation attenuation, qcm_SkinLightView view, qcm_F586PostNormal normal, qcm_F586PostEnvironment environment, qcm_F586PFrame reconstructed, qcm_F586PGate scene);
qcm_SkinLocalRow f586s_local_row(uint media_height);
uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
uint f586_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
uint f586_status_or(uint word,uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word],flags,previous); return previous; }
// Current file validity and uploaded source mips replace CPU proof parameters.
uint file_f586s_raw_ready() { return select(engine_source_record_validated(), 1u, 0u); }
uint file_f586s_brdf_ready() { return select(engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain(), 1u, 0u); }
uint file_f586_h_ready() { return select(engine_f586_h_lut_has_source_mip(0u) && engine_f586_h_lut_has_source_mip_chain(), 1u, 0u); }
uint file_f586s_noise_ready() { return select(engine_f586s_noise_has_source_mip(0u) && engine_f586s_noise_has_source_mip_chain(), 1u, 0u); }
uint file_f586s_r5_ready() { return select(engine_f586s_prefix_r5_has_source_mip(0u), 1u, 0u); }
uint4 file_f586s_assets_l0() { return uint4(select(engine_f586s_l0_gate_has_source_mip(0u), 1u, 0u), select(engine_f586s_l0_color_has_source_mip(0u), 1u, 0u), select(engine_f586s_l0_normal_has_source_mip(0u), 1u, 0u), select(engine_f586s_l0_side_has_source_mip(0u), 1u, 0u)); }
uint file_f586s_sg_angular_ready() { return select(engine_f586_sg_angular_has_source_mip(0u) && engine_f586_sg_angular_has_source_mip_chain(), 1u, 0u); }
uint file_f586s_sg_roughness_ready() { return select(engine_f586_sg_roughness_has_source_mip(0u) && engine_f586_sg_roughness_has_source_mip_chain(), 1u, 0u); }
// Bounded own f586 single first-iteration child. Strict tagged Log is approved; later whole consumers remain incomplete.
// Registered private source caller when this candidate is applied; strict transmission does not complete later material consumers.
// Consume only after its TOML/provider/actual Native resource closure is completed.
// All actual hardware samples below precede plan-failure rejection or varying discard.
// Libraries never fill free sampled RGB or transmission packets.

F586SCollected F586SCollected_make(qcm_F586MResult result, float4 prefix_r5) { F586SCollected result_struct = {result, prefix_r5}; return result_struct; }

F586SAssetGates F586SAssetGates_make(qcm_F586MGate gate_tex, qcm_F586MGate colour, qcm_F586MGate normal, qcm_F586MGate side) { F586SAssetGates result_struct = {gate_tex, colour, normal, side}; return result_struct; }
qcm_F586MSample f586s_sample_endpoint(float4 value, qcm_F586MGate asset, qcm_F586MGate sampling, qcm_F586MGate sampler_gate_value, qcm_F586MGate quad, uint resource_id, uint offset, uint k, uint sampler_register, float2 uv) {
    qcm_F586MSample r = (qcm_F586MSample)0;r.gate=sampling;r.asset_gate=asset;r.sampler_gate=sampler_gate_value;r.quad_gate=quad;r.resource_id=resource_id;r.offset=offset;r.layer=k;r.sampler_register=sampler_register;r.uv=uv;r.value=value;return r;
}
F586SCollected f586s_collect(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count, F586SAssetGates assets[3], qcm_F586MGate sampling, qcm_F586MGate sampler9, qcm_F586MGate sampler11, qcm_F586MGate quad, qcm_F586MWord raw_r8_y) {
    qcm_F586MPlanSet prepared = qcm_f586m_prepare(raws,instances,runtime,count);
    qcm_F586MLayerSamples samples[3] = {(qcm_F586MLayerSamples)0, (qcm_F586MLayerSamples)0, (qcm_F586MLayerSamples)0};
    // Physical binding sites are statically distinct. count is uniform source U32.
    // The exact raw profile must be uniform as well; otherwise implicit uniformity is
    // not qualified and this fragment must not be enabled.
    if (count.value>0u) {
        qcm_F586MPlan plan = prepared.plans[0];
        // Safety-only address on failed varying plan. It never changes computed0.
        precise float2 uv = select(plan.computed==1u, plan.uv, ((float2)(0.0)));
        precise float2 gate_uv = select(qcm_f586m_finite2(runtime.texcoords0.value), runtime.texcoords0.value, ((float2)(0.0)));
        precise float4 gate_value = sample_f586s_l0_gate(gate_uv);
        samples[0].gate_sample=f586s_sample_endpoint(gate_value,assets[0].gate_tex,sampling,sampler11,quad,81u,332u,0u,11u,gate_uv);
        if ((raws[0].words[0].y&8192u)!=0u) {
            if ((raws[0].words[0].x&128u)!=0u) {
                precise float4 value = sample_f586s_l0_color(uv);
                samples[0].colour=f586s_sample_endpoint(value,assets[0].colour,sampling,sampler9,quad,71u,300u,0u,9u,plan.uv);
            }
            if ((raws[0].words[0].x&256u)!=0u) {
                precise float4 value = sample_f586s_l0_normal(uv);
                samples[0].normal=f586s_sample_endpoint(value,assets[0].normal,sampling,sampler9,quad,72u,304u,0u,9u,plan.uv);
            }
            if ((raws[0].words[0].x&507904u)!=0u) {
                precise float4 value = sample_f586s_l0_side(uv);
                samples[0].side=f586s_sample_endpoint(value,assets[0].side,sampling,sampler11,quad,78u,328u,0u,11u,plan.uv);
            }
        }
    }
    precise float4 r5 = ((float4)(0));
    if ((raw_r8_y.value&6u)==6u) {precise float2 safe_uv = select(qcm_f586m_finite2(runtime.texcoords0.value), runtime.texcoords0.value, ((float2)(0)));r5=sample_f586s_prefix_r5(safe_uv);}
    // Generated sample_* has a disabled-texturing fallback. It is never an accepted
    // own material sample. Reject only after the original implicit sampling sites.
    if (frame.light_count.y==0u) {return F586SCollected_make(qcm_f586m_fail_result(qcm_F586M_QUALIFICATION),r5);}
    if (prepared.issues!=0u||prepared.computed!=1u) {return F586SCollected_make(qcm_f586m_fail_result(prepared.issues|select(prepared.computed!=1u, qcm_F586M_QUALIFICATION, 0u)),r5);}
    qcm_F586MScalar scene_y = qcm_F586MScalar_make(runtime.scene30.gate,runtime.scene30.value.y);
    return F586SCollected_make(qcm_f586m_layers(raws,prepared.plans,samples,count,runtime.colour,scene_y,raw_r8_y),r5);
}

qcm_F586PGate f586s_pg(uint4 t) {return qcm_F586PGate_make(t.x,select(t.z==1u, t.y, 0u),t.z);}
qcm_F586MGate f586s_mg(uint4 t) {return qcm_F586MGate_make(t.x,select(t.z==1u, t.y, 0u),t.z);}
qcm_F586MGate f586s_asset(uint v) {return qcm_F586MGate_make(v,v,2u);}
F586SAttributes f586s_evaluate_own(Surface s) {
    F586SAttributes a = (F586SAttributes)0;a.profile=params.f586s_profile;
    // Authored preview screen adapter; original camera/native reconstruction is unverified.
    uint preview_screen_issues = 0u;precise float2 preview_camera8 = params.f586s_camera8_zw;
    if (params.f586s_screen_input_mode==1u) {
        uint2 actual_viewport = engine_viewport_extent();
        if (any(actual_viewport==((uint2)(0u)))) {preview_screen_issues=qcm_F586M_DOMAIN;}
        else {preview_camera8=((float2)(1.0))/((float2)(actual_viewport));}
    } else if (params.f586s_screen_input_mode!=0u) {preview_screen_issues=qcm_F586M_DOMAIN;}

    qcm_F586PGate pg = f586s_pg(params.f586s_scope_tags);
    qcm_F586PScope scope = qcm_f586p_scope(qcm_F586PScopeInputs_make(qcm_F586PWord4_make(pg,params.f586s_pipeline),qcm_F586PWord4_make(pg,params.f586s_t24_786448),qcm_F586PWord4_make(pg,params.f586s_t24_786464),qcm_F586PWord4_make(pg,params.f586s_t24_786480),qcm_F586PWord4_make(pg,params.f586s_t0_instance_bits),qcm_F586PWord4_make(pg,params.f586s_t24_entity_4194304),qcm_F586PWord4_make(pg,params.f586s_t24_entity_4194320),qcm_F586PWord4_make(pg,params.f586s_t24_entity_4194336)));
    qcm_F586PGate gg = f586s_pg(params.f586s_geometry_tags);
    qcm_F586PFrame reconstructed = qcm_f586p_frame(qcm_F586PVec2_make(gg,s.fragment_position.xy),qcm_F586PScalar_make(gg,params.f586s_camera9_x),qcm_F586PVec3_make(gg,params.f586s_selfvis),qcm_F586PWord_make(gg,select(s.front_facing, 1u, 0u)),qcm_F586PVec2_make(gg,preview_camera8),qcm_F586PVec3_make(gg,params.f586s_scene134),qcm_F586PVec3_make(gg,params.f586s_scene135),qcm_F586PVec3_make(gg,params.f586s_scene136),qcm_F586PScalar_make(gg,s.fragment_position.w));
    qcm_F586PGate pattern_gate = f586s_pg(params.f586s_frame_pattern_tags);
    qcm_F586PGate raw_prefix_gate = qcm_F586PGate_make((file_f586s_raw_ready()),(file_f586s_raw_ready()),2u);
    qcm_F586PFrameOverride frame_pattern = qcm_f586p_frame_override(qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),scope,qcm_F586PVec2_make(gg,s.fragment_position.xy*params.f586s_camera9_x),qcm_F586PVec2_make(gg,preview_camera8),qcm_F586PWord_make(pattern_gate,params.f586s_frame_t8_flags316),qcm_F586PWord_make(pattern_gate,params.f586s_frame_t8_word318),qcm_F586PVec4_make(pattern_gate,params.f586s_scene22),qcm_F586PScalar_make(pattern_gate,params.f586s_scene504_z),qcm_F586PVec4_make(pattern_gate,params.f586s_scene21));
    qcm_F586PNoisePlan noise_plan = qcm_f586p_noise_plan(qcm_F586PVec2_make(gg,s.fragment_position.xy),qcm_F586PScalar_make(gg,params.f586s_camera9_x),qcm_F586PScalar_make(gg,params.f586s_scene39_z));
    uint4 noise_view = engine_f586s_noise_view_info();
    // The original four real Loads precede local material sampling. Failed plans
    // may use safety coordinates only; their values never become qualified.
    float noise_values[4] = {(float)0, (float)0, (float)0, (float)0};
    {
        uint k = 0u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586s_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 1u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586s_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 2u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586s_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 3u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586s_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    uint prelude_issues = scope.issues|reconstructed.issues|noise_plan.issues|preview_screen_issues;
    if ((file_f586s_noise_ready())!=1u || any(noise_view!=uint4(128u, 128u, 64u, 1u))) {prelude_issues|=qcm_F586M_MISSING;}
    if (noise_plan.computed!=1u || reconstructed.computed!=1u || scope.computed!=1u) {prelude_issues|=qcm_F586M_QUALIFICATION;}
    if (!all(bool4(qcm_f586m_finite(noise_values[0]),qcm_f586m_finite(noise_values[1]),qcm_f586m_finite(noise_values[2]),qcm_f586m_finite(noise_values[3])))) {prelude_issues|=qcm_F586M_NONFINITE;}
    // F1024..1032 is mandatory even where later use is skipped.
    precise float3 negative_view = ((float3)(0));precise float3 away_view = ((float3)(0));
    precise float3 position = reconstructed.position281_283_285;
    precise float norm2 = dot(position,position);
    if (reconstructed.computed==1u) {
        if (!qcm_f586m_finite(norm2)) {prelude_issues|=qcm_F586M_NONFINITE;}
        else if (norm2<=0.0) {prelude_issues|=qcm_F586M_DOMAIN;}
        else {precise float inv = rsqrt(norm2);precise float3 q = inv*position;away_view=q;negative_view=((float3)(-0.0))-q;precise float nv = dot(negative_view,s.raw_world_normal*select(s.front_facing, 1.0, -1.0));if (!qcm_f586m_finite(inv)||!qcm_f586m_finite3(q)||!qcm_f586m_finite3(negative_view)||!qcm_f586m_finite(nv)) {prelude_issues|=qcm_F586M_NONFINITE;}}
    }
    qcm_F586MRaw raws[3] = {(qcm_F586MRaw)0, (qcm_F586MRaw)0, (qcm_F586MRaw)0};qcm_F586MInstance instances[3] = {(qcm_F586MInstance)0, (qcm_F586MInstance)0, (qcm_F586MInstance)0};F586SAssetGates assets[3] = {(F586SAssetGates)0, (F586SAssetGates)0, (F586SAssetGates)0};
    qcm_F586MGate raw_gate = qcm_F586MGate_make((file_f586s_raw_ready()),(file_f586s_raw_ready()),2u);
    raws[0].gate=raw_gate;raws[0].layer=0u;raws[0].record_layers=params.f586s_source_layers;
    raws[0].words[0]=params.f586s_l0_r85;
    raws[0].words[1]=params.f586s_l0_r86;
    raws[0].words[2]=params.f586s_l0_r87;
    raws[0].words[3]=params.f586s_l0_r88;
    raws[0].words[4]=params.f586s_l0_r89;
    raws[0].words[5]=params.f586s_l0_r90;
    raws[0].words[6]=params.f586s_l0_r91;
    raws[0].words[7]=params.f586s_l0_r92;
    raws[0].words[8]=params.f586s_l0_r93;
    raws[0].words[9]=params.f586s_l0_r95;
    instances[0]=qcm_F586MInstance_make(f586s_mg(params.f586s_t8_tags_l0),0u,scope.instance167,params.f586s_t8_flags_l0,params.f586s_t8_words_l0,params.f586s_t8_frame_l0);
    assets[0]=F586SAssetGates_make(f586s_asset((file_f586s_assets_l0()).x),f586s_asset((file_f586s_assets_l0()).y),f586s_asset((file_f586s_assets_l0()).z),f586s_asset((file_f586s_assets_l0()).w));
    qcm_F586MGate scope_m = qcm_F586MGate_make(select(scope.computed==1u, 1u, 0u),select(scope.issues==0u, 1u, 0u),params.f586s_scope_tags.z);
    qcm_F586MRuntime runtime = qcm_F586MRuntime_make(qcm_F586MVec2_make(f586s_mg(params.f586s_scene30_tags),params.f586s_scene30_xy),qcm_F586MScalar_make(f586s_mg(params.f586s_scene504_tags),params.f586s_scene504_w),qcm_F586MVec2_make(f586s_mg(params.f586s_sampling_tags),s.uv),qcm_F586MVec4_make(f586s_mg(params.f586s_color_tags),params.f586s_color),qcm_F586MWord_make(scope_m,scope.instance167),qcm_F586MWord_make(scope_m,select(scope.tint204, 1u, 0u)),qcm_F586MWord_make(scope_m,scope.selected_bits197_200.w),params.f586s_r77,raw_gate);
    // R5 is sampled by the collector after local sites and before varying guards.
    F586SCollected collected = f586s_collect(raws,instances,runtime,qcm_F586MWord_make(f586s_mg(params.f586s_runtime_count_tags),params.f586s_runtime_count),assets,f586s_mg(params.f586s_sampling_tags),f586s_mg(params.f586s_sampler9_tags),f586s_mg(params.f586s_sampler11_tags),f586s_mg(params.f586s_quad_tags),qcm_F586MWord_make(raw_gate,params.f586s_r8.y));
    qcm_F586MResult result = collected.result;
    // Actual samplers have all executed before this first varying entry return.
    qcm_F586PGate post_gate = f586s_pg(params.f586s_post_scene_tags);
    qcm_F586PGate result_gate = qcm_F586PGate_make(1u,1u,1u);
    qcm_F586PGate r5_tags = f586s_pg(params.f586s_sampling_tags);
    qcm_F586PGate r5_source = qcm_F586PGate_make((file_f586s_r5_ready()),(file_f586s_r5_ready()),2u);
    // Asset and same-UV/SamplerState/quad provenance are independent for original R5.
    uint r5_issues = qcm_f586p_gate(r5_source)|qcm_f586p_gate(r5_tags)|qcm_f586m_gate(f586s_mg(params.f586s_sampler11_tags))|qcm_f586m_gate(f586s_mg(params.f586s_quad_tags));
    qcm_F586PGate r5_gate = qcm_F586PGate_make(select(r5_issues==0u, 1u, 0u),select(r5_issues==0u, 1u, 0u),1u);
    qcm_F586PAffine affine = qcm_f586p_affine(qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r36),qcm_F586PScalar_make(post_gate,params.f586s_scene23_x),qcm_F586PVec2_make(pg,scope.entity184_185),qcm_F586PScalar_make(r5_gate,collected.prefix_r5.x));
    qcm_F586POverride overridden = qcm_f586p_override(qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),scope,qcm_F586PVec3_make(result_gate,result.carry.colour),qcm_F586PVec3_make(result_gate,result.carry.emission),qcm_F586PWord_make(post_gate,params.f586s_scene20_x),qcm_F586PVec3_make(pattern_gate,frame_pattern.rgb579),qcm_F586PScalar_make(pattern_gate,frame_pattern.weight582));
    qcm_F586PInstance instanced = qcm_f586p_instance(scope,overridden,qcm_F586PWord_make(raw_prefix_gate,params.f586s_r77.w));
    qcm_F586PGate overlay_gate = f586s_pg(params.f586s_overlay_tags);
    qcm_F586POverlayPlan overlay = qcm_f586p_overlay_plan(qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),scope,qcm_F586PScalar_make(overlay_gate,params.f586s_camera5_x),qcm_F586PWord_make(overlay_gate,params.f586s_scene248_z));
    qcm_F586PGate sg = f586s_pg(params.f586s_environment_tags);
    qcm_F586PClassPlan cp = qcm_f586p_class_plan(qcm_F586PScalar_make(sg,params.f586s_sh_red_x),qcm_F586PScalar_make(overlay_gate,params.f586s_camera5_x),qcm_F586PWord_make(sg,params.f586s_scene24_x),reconstructed);
    // The actual no-global-t81 request branch does not consume either absent endpoint.
    qcm_F586PScalar absent = (qcm_F586PScalar)0;
    qcm_F586PClass classification = qcm_f586p_class_finish(cp,absent,absent);
    qcm_F586PostBasis basis = qcm_f586_post_basis(gg,s.raw_world_normal,s.world_tangent,s.front_facing,reconstructed);
    qcm_F586PostNormal normal = qcm_f586_post_normal(result,qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),basis,s.front_facing);
    qcm_F586PostSurface surface = qcm_f586_post_surface(result,qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),instanced,normal,overlay,classification,qcm_F586PWord_make(sg,params.f586s_scene24_x),affine,qcm_F586PScalar_make(result_gate,result.carry.slot710));
    qcm_F586PostEnvironment environment = qcm_f586_post_environment(surface,qcm_F586PWord_make(sg,params.f586s_environment_word),qcm_F586PVec3_make(sg,params.f586s_camera6),reconstructed);
    qcm_F586PostVisibility visibility = qcm_f586_post_visibility(scope,environment,result,reconstructed,surface,qcm_F586PVec2_make(sg,params.f586s_scene726),qcm_F586PWord_make(sg,params.f586s_scene724_x));
    qcm_SkinLightView view = qcm_f586_post_view(gg,surface,away_view,negative_view);
    qcm_F586PostAttenuation attenuation = qcm_f586_post_attenuation(surface,normal,basis,qcm_F586PScalar_make(sg,params.f586s_scene42_y),qcm_F586PScalar_make(sg,params.f586s_selfvis_w),qcm_F586PScalar_make(sg,params.f586s_scalar77),view,qcm_F586PScalar_make(f586s_pg(params.f586s_scene30_tags),params.f586s_scene30_xy.y),qcm_F586PWord_make(sg,asuint(params.f586s_scene30_w)));
    // Mandatory source derivatives are collected at uniform entry control,
    // before the first varying entry return. Failed operand storage remains
    // unavailable. Origin1 accepts current preview derivatives, not native quad equivalence;
    // failed source operands still reject through their own computed/issues/finite checks.
    precise float3 object_x = ddx_coarse(s.model_position);precise float3 object_y = ddy_coarse(s.model_position);
    precise float2 uv_coarse_x = ddx_coarse(s.uv);precise float2 uv_coarse_y = ddy_coarse(s.uv);
    precise float2 uv_fine_x = ddx_fine(s.uv);precise float2 uv_fine_y = ddy_fine(s.uv);
    precise float3 geometric_x = ddx_coarse(normal.geometric);precise float3 geometric_y = ddy_coarse(normal.geometric);
    precise float nv_x = ddx_coarse(view.nv);precise float nv_y = ddy_coarse(view.nv);
    precise float4 fine_scaled = float4(params.f586s_camera9_z*uv_fine_x.x, params.f586s_camera9_z*uv_fine_x.y, params.f586s_camera9_z*uv_fine_y.x, uv_fine_y.y*params.f586s_camera9_z);
    uint issues = prelude_issues|frame_pattern.issues|result.issues|basis.issues|normal.issues|surface.issues|environment.issues|visibility.issues|attenuation.issues|view.issues;
    if (frame_pattern.computed!=1u||result.computed!=1u||basis.computed!=1u||normal.computed!=1u||surface.computed!=1u||environment.computed!=1u||visibility.computed!=1u||attenuation.computed!=1u) {issues|=qcm_F586M_QUALIFICATION;}
    issues|=qcm_f586p_gate(f586s_pg(params.f586s_full_quad_tags));
    if (!qcm_f586p_finite3(object_x)||!qcm_f586p_finite3(object_y)||!qcm_f586p_finite2(uv_coarse_x)||!qcm_f586p_finite2(uv_coarse_y)||!qcm_f586p_finite4(fine_scaled)||!qcm_f586p_finite3(geometric_x)||!qcm_f586p_finite3(geometric_y)||!qcm_f586p_finite(nv_x)||!qcm_f586p_finite(nv_y)) {issues|=qcm_F586M_NONFINITE;}
    a.issues=issues;a.carry=surface.carry;a.normal=normal;a.surface=surface;a.attenuation=attenuation;a.view=view;
    if (issues!=0u) {return a;}
    qcm_F586PGate lg = f586s_pg(params.f586s_lighting_tags);
    qcm_F586PGate cg = f586s_pg(params.f586s_camera9_tags);
    qcm_SkinLightScalar rough = qcm_skin_lighting_filtered_roughness(qcm_f586p_gate(cg)==0u,surface.ordinary_g,normal.geometric,geometric_x,geometric_y,params.f586s_camera9_z);
    a.material=qcm_f586_post_material(qcm_F586PWord4_make(raw_prefix_gate,params.f586s_r8),surface,environment,attenuation,rough);
    a.issues|=a.material.issues|rough.issues|qcm_f586p_gate(lg);
    if (!s.sample_index_available||s.sample_index>=4u||frame.light_count.z!=4u) {a.issues|=qcm_skin_lighting_issue_control;}
    qcm_F586PGate auxg = f586s_pg(params.f586s_aux_tags);
    a.aux=qcm_skin_lighting_screen_mfp(a.material,qcm_f586p_gate(auxg)==0u,surface.mfp,s.fragment_position.w,params.f586s_aux_camera8_z,params.f586s_scene133_z,params.scene273_x,params.f586s_scene273_y,result.carry.prior713);
    a.issues|=a.aux.issues;if (params.f586s_sss_enable>1u) {a.issues|=qcm_skin_lighting_issue_control;}
    if ((file_f586s_brdf_ready())!=1u||any(f586_query_2d(brdf_energy_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(brdf_energy_texture, 0u).z!=1u) {a.issues|=qcm_skin_lighting_issue_missing_input;}
    if (params.f586s_probe_mode>1u||params.f586s_probe_mode==1u&&(params.f586s_sh_mode!=1||params.f586s_reflection_mode!=1||(a.material.raw_r8.z&0x100000u)!=0u)) {a.issues|=qcm_f586p_unsupported;}
    if (a.issues!=0u) {return a;}
    qcm_SkinLightUV view_uv = qcm_skin_lighting_view_lut_uv(view.nv,rough.value);
    a.issues|=view_uv.issues;if (a.issues!=0u) {return a;}
    precise float4 view_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(view_uv.value,engine_texture_metrics.values[25]), 0.0);
    qcm_SkinLightScalar frame_h = qcm_skin_lighting_frame_h(true,nv_x,nv_y,params.f586s_entity_e12,params.f586s_scene7_y,params.f586s_scene7_z);
    // Optional original SH producer; mode0 preserves the previous explicit
    // irradiance endpoint, mode1 computes it from authored primitive coefficients.
    if (params.f586s_sh_mode!=0&&params.f586s_sh_mode!=1) {a.issues|=qcm_skin_lighting_issue_control;return a;}
    precise float3 front_irradiance = params.f586s_front_irradiance;
    precise float3 back_irradiance = params.f586s_back_irradiance;
    precise float3 reflection_radiance = params.f586s_reflection_radiance;
    qcm_F586PostReflection reflection_result = (qcm_F586PostReflection)0;
    if (params.f586s_reflection_mode!=0&&params.f586s_reflection_mode!=1) {a.issues|=qcm_skin_lighting_issue_control;return a;}
    if (params.f586s_reflection_mode==1&&params.f586s_sh_mode!=1) {a.issues|=qcm_f586p_unsupported;return a;}
    if (params.f586s_sh_mode==1) {
        qcm_F586PostSH sh = qcm_f586_post_sh(surface,normal,attenuation,view,visibility,environment,
            qcm_F586PVec4_make(lg,float4(params.f586s_sh_red_x, params.f586s_sh_red_yzw)),
            qcm_F586PVec4_make(lg,params.f586s_sh_green),qcm_F586PVec4_make(lg,params.f586s_sh_blue),
            qcm_F586PScalar_make(f586s_pg(params.f586s_scene30_tags),params.f586s_scene30_xy.x),
            qcm_F586PWord_make(sg,asuint(params.f586s_scene30_w)),qcm_F586PWord_make(sg,params.f586s_scene724_x),
            qcm_F586PScalar_make(sg,params.f586s_scene724_w));
        a.issues|=sh.issues;if (sh.computed!=1u) {a.issues|=qcm_f586p_qualification;}
        if (a.issues!=0u) {return a;}
        front_irradiance=sh.front7232;back_irradiance=sh.back7236;
        if (params.f586s_reflection_mode==1&&(a.material.raw_r8.z&0x100000u)==0u) {
            if (params.f586s_probe_mode==1u) {
                reflection_result=f586s_probe_reflection(s,a.material,sh,attenuation,view,normal,environment,reconstructed,sg);
                a.issues|=reflection_result.issues;if (reflection_result.computed!=1u) {a.issues|=qcm_f586p_qualification;}
                if (a.issues!=0u) {return a;}
            } else {
            qcm_F586PostReflectionPlan reflection_plan = qcm_f586_post_reflection_plan(a.material,sh,view.nv,true,view_sample);
            a.issues|=reflection_plan.issues;if (reflection_plan.computed!=1u) {a.issues|=qcm_f586p_qualification;}
            if (a.issues!=0u) {return a;}
            precise float3 h_sample = ((float3)(0.0));bool h_sample_provided = false;
            if (reflection_plan.h_required) {
                if ((file_f586_h_ready())!=1u||any(f586_query_2d(f586_h_lut_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(f586_h_lut_texture, 0u).z!=7u) {
                    a.issues|=qcm_skin_lighting_issue_missing_input;return a;
                }
                // Original t31 and t32 both use s3. Alias has no private SamplerState symbol.
                h_sample=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(reflection_plan.h_uv,engine_texture_metrics.values[27]), 0.0).rgb;
                h_sample_provided=true;
            }
            reflection_result=qcm_f586_post_reflection_direct(a.material,reflection_plan,h_sample_provided,h_sample,
                qcm_F586PWord_make(lg,asuint(params.f586s_reflection_scene234_x)),
                qcm_F586PScalar_make(lg,params.f586s_reflection_scene235_y),
                qcm_F586PVec4_make(lg,params.f586s_reflection_scene384),
                qcm_F586PVec2_make(lg,params.f586s_reflection_scene383_zw));
            a.issues|=reflection_result.issues;if (reflection_result.computed!=1u) {a.issues|=qcm_f586p_qualification;}
            if (a.issues!=0u) {return a;}
            }
            reflection_radiance=reflection_result.radiance9699;
        }
        // Mode1 can consume the generated/authored t33 through the complete
        // bounded one-row selector. SG has independent Native LUTs; class3/SSR/child requests remain separate.
    }
    qcm_SkinLightEntityResponse entity = qcm_skin_lighting_entity_response(true,surface.diffuse,view.nv,front_irradiance,a.material.emission,params.f586s_entity_k8,params.f586s_entity_k16,params.f586s_entity_color,params.f586s_entity48,params.f586s_scene7_x,frame_h);
    qcm_SkinLightAmbientInputs ai = qcm_SkinLightAmbientInputs_make(true,front_irradiance,back_irradiance,reflection_radiance,entity,true,view_sample);
    qcm_SkinLightAmbient ambient = (qcm_SkinLightAmbient)0;
    if (params.f586s_reflection_mode==1&&(a.material.raw_r8.z&0x100000u)==0u) {
        ambient=qcm_f586_post_ambient_reflection(a.material,view.nv,ai,reflection_result);
    } else {
        ambient=qcm_skin_lighting_ambient(a.material,view.nv,ai);
    }
    a.issues|=frame_h.issues|entity.issues|ambient.issues;
    if (a.issues!=0u) {return a;}
    qcm_F586PGate mg = f586s_pg(params.f586s_main_tags);qcm_F586PGate vg = f586s_pg(params.f586s_main_visibility_tags);
    qcm_SkinLightMainInputs mi = (qcm_SkinLightMainInputs)0;
    mi.provided=qcm_f586p_gate(mg)==0u;mi.direction=params.f586s_main_direction;mi.control_w=params.f586s_main_control_w;
    mi.radiance_rgb=params.f586s_main_radiance;mi.exposure=params.f586s_main_exposure;mi.width_normalization=params.f586s_main_width;mi.cap_threshold=params.f586s_main_cap;
    mi.smoothness_mode=params.f586s_main_smoothness_mode;mi.smoothness_multiplier=params.f586s_main_smoothness_multiplier;
    mi.visibility_provided=qcm_f586p_gate(vg)==0u;mi.visibility_rgb=params.f586s_main_visibility;
    // Source %6376 was produced by the actual scene724/weight inactive branch.
    mi.self_visibility_provided=visibility.computed==1u&&visibility.issues==0u;mi.self_visibility=visibility.visibility6376;mi.scene724_x=int(params.f586s_scene724_x);
    qcm_SkinLightMain main = (qcm_SkinLightMain)0;
    if (a.material.h_material>0.0) {
        qcm_SkinLightMaterial h_main_material = a.material;h_main_material.occlusion=surface.carry.o;
        qcm_SkinLightMainHPlan h_main_plan = qcm_skin_lighting_main_h_plan(h_main_material,view,ambient,mi);
        a.issues|=h_main_plan.issues;if (a.issues!=0u) {return a;}
        qcm_SkinLightMainHFresnel h_fresnel = (qcm_SkinLightMainHFresnel)0;
        bool h_energy_provided = false;precise float3 h_energy_rgb = ((float3)(0.0));
        if (h_main_plan.light_active) {
            if ((file_f586_h_ready())!=1u||any(f586_query_2d(f586_h_lut_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(f586_h_lut_texture, 0u).z!=7u) {
                a.issues|=qcm_skin_lighting_issue_missing_input;return a;
            }
            precise float3 h_fresnel_rgb = f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_fresnel_uv,engine_texture_metrics.values[27]), 0.0).rgb;
            h_fresnel=qcm_skin_lighting_main_h_fresnel(h_main_plan.fresnel,h_main_material.f0,true,h_fresnel_rgb);
            a.issues|=h_fresnel.issues;if (a.issues!=0u) {return a;}
            mi.t31_rgba=brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.t31_uv,engine_texture_metrics.values[25]), 0.0);mi.t31_sample_provided=true;
            h_energy_rgb=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_energy_uv,engine_texture_metrics.values[27]), 0.0).rgb;
            h_energy_provided=true;
        }
        main=qcm_skin_lighting_main_h_finish(h_main_material,view,ambient,mi,h_main_plan,
            h_fresnel,h_energy_provided,h_energy_rgb);
    } else {
    bool main_samples = mi.provided&&qcm_skin_lighting_finite(mi.control_w)&&mi.control_w>=-1.0&&(a.material.raw_r8.y&0x40000u)==0u;
    if (main_samples&&mi.control_w>=0.0) {main_samples=mi.visibility_provided&&qcm_skin_lighting_finite3(mi.visibility_rgb)&&min(mi.visibility_rgb.x,min(mi.visibility_rgb.y,mi.visibility_rgb.z))>=asfloat(0x38800000u);}
    if (main_samples) {
        precise float multiplier = select(mi.smoothness_mode==2, 1.0, mi.smoothness_multiplier);
        precise float g1 = multiplier*(1.0-rough.value);precise float raw_nl = dot(mi.direction,a.material.normal);
        qcm_SkinLightUV main_uv = qcm_skin_lighting_main_lut_uv(raw_nl,g1);a.issues|=main_uv.issues;if (a.issues!=0u) {return a;}
        mi.t31_rgba=brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value,engine_texture_metrics.values[25]), 0.0);mi.t31_sample_provided=true;
    }
    // Original raw late O5685 is distinct from ambient min(O5685,6543)=6668.
    // The bounded surface/environment/visibility producers reject every path
    // that could update O after the layer carry; attenuation has checked it finite.
    qcm_SkinLightMaterial main_material = a.material;
    main_material.occlusion=surface.carry.o;
    main=qcm_skin_lighting_main(main_material,view,ambient,mi);
    }
    qcm_F586PGate localg = f586s_pg(params.f586s_local_list_tags);
    uint local_issues = qcm_skin_lighting_local_list_issues(a.material,qcm_f586p_gate(localg)==0u,params.f586s_scene71_x);
    qcm_SkinLightMain local = (qcm_SkinLightMain)0;
    if (params.f586s_scene71_x!=0&&(a.material.raw_r8.x&0x10000000u)==0u) {
        qcm_SkinLocalRow row = f586s_local_row(environment.height3974);
        qcm_SkinLocalPlan plan = qcm_skin_lighting_local_plan(a.material,view,qcm_f586p_gate(localg)==0u,params.f586s_scene71_x,row,reconstructed.position281_283_285,surface.carry.o,mi.exposure,mi.self_visibility_provided,mi.self_visibility,mi.scene724_x);
        local_issues=plan.issues;
        local.issues=plan.issues;
        if (plan.issues==0u&&plan.light_active) {
            precise float4 energy_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(plan.uv,engine_texture_metrics.values[25]), 0.0);
            local=qcm_skin_lighting_local_finish(a.material,ambient,plan,true,energy_sample);
        }
        local_issues|=local.issues;
    }
    qcm_SkinLightResponse lighting = qcm_skin_lighting_local_add(qcm_skin_lighting_combine(ambient,main,local_issues),local);
    qcm_F586PGate entityg = f586s_pg(params.f586s_entity_scale_tags);
    a.mrt=qcm_skin_lighting_terminal(a.material,lighting,a.aux,qcm_f586p_gate(entityg)==0u,params.f586s_entity_scale,environment.flags3891);
    a.issues|=main.issues|local_issues|lighting.issues|a.mrt.issues;
    return a;
}

F586SAttributes evaluate_material(Surface s) {return f586s_evaluate_own(s);}

// Registered own Side17 S/D and typed aux replay. Off has no producer/store.
static const uint f586s_sss_covered = 0x80000000u;
static const uint f586s_sss_d_valid = 0x40000000u;
static const uint f586s_sss_issue_replay_domain = 0x400000u;
static const uint f586s_sss_issue_competing_writer = 0x800000u;



// Software qualification precedes any storage side effect; read-only depth
// alone does not establish early fragment-store suppression. Device-Z is
// copied from the completed opaque sample, not reconstructed from linear R.
SkinF586MSampleAddress f586s_sss_replay_address(Surface s) {
    SkinF586MSampleAddress result = (SkinF586MSampleAddress)0;
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (!s.sample_index_available || s.sample_index >= 4u || frame.light_count.z != 4u
        || any(viewport == ((uint2)(0u))) || any(grid != viewport * 2u)
        || any(f586_query_2d(engine_scene_sample_depth, 0u).xy != grid)
        || !qcm_skin_lighting_finite4(s.fragment_position)
        || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))
        || params.preview_owner_domain_ready != 1.0) {
        result.issues = f586s_sss_issue_replay_domain;
        return result;
    }
    result.pixel = ((uint2)(s.fragment_position.xy));
    result.grid = result.pixel * 2u + uint2(s.sample_index & 1u, s.sample_index >> 1u);
    result.word = result.grid.y * grid.x + result.grid.x;
    if (result.word >= f586_status_count()) {
        result.issues = f586s_sss_issue_replay_domain;
        return result;
    }
    precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(result.grid)), 0)).rg;
    result.eligible = qcm_skin_lighting_finite(pair.y) && pair.y == s.fragment_position.z;
    return result;
}

void fs_f586s_sss_preparation(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586s_profile != 1u || params.f586s_sss_enable != 1u) { return; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    F586SAttributes a = evaluate_material(s);
    F586SAttributes produced = a;
    SkinF586MSampleAddress address = f586s_sss_replay_address(s);
    if (address.issues != 0u || !address.eligible) { return; }
    uint old = f586_status_or(address.word, f586s_sss_covered | produced.issues);
    if ((old & f586s_sss_covered) != 0u) {
        // Two eligible skin invocations cannot silently race their aux stores.
        // An explicit issue rejects the cell, even if their colors look alike.
        f586_status_or(address.word, f586s_sss_issue_competing_writer);
        return;
    }
    if (produced.issues != 0u) { return; }
    engine_preparation_skin_aux[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.aux_write);
    if (produced.aux.write_albedo) {
        engine_preparation_skin_albedo[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.albedo_write);
    }
}



SkinF586MMrtOutput fs_f586s_sss_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586s_profile != 1u || params.f586s_sss_enable != 1u) { discard; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    F586SAttributes a = evaluate_material(s);
    F586SAttributes produced = a;
    SkinF586MSampleAddress address = f586s_sss_replay_address(s);
    SkinF586MMrtOutput output = (SkinF586MMrtOutput)0;
    output.coverage = 1u << sample_index;
    // The preview primary stores this exact fragment F32 depth. Keep the
    // read-only MRT depth test on that same source after software ownership
    // qualification; a separate fixed-function value could reject its color
    // writes after the status atomic. This is explicit preview transport.
    output.depth = s.fragment_position.z;
    if (address.issues != 0u) {
        output.specular = ((float3)(0.0));
        return output;
    }
    if (!address.eligible) { discard; }
    if (produced.issues != 0u) {
        f586_status_or(address.word, f586s_sss_covered | produced.issues);
        output.specular = ((float3)(0.0));
        return output;
    }
    // D_VALID is never written by geometry or on a failed producer. Duplicate
    // replay writers remain unavailable; the later resolve observes the issue.
    uint old = f586_status_or(address.word, f586s_sss_d_valid);
    if ((old & f586s_sss_d_valid) != 0u) {
        f586_status_or(address.word, f586s_sss_issue_competing_writer);
        output.specular = ((float3)(0.0));
        return output;
    }
    output.specular = produced.mrt.target0.rgb;
    output.diffuse = produced.mrt.target1.rgb;
    return output;
}


// Complete bounded authored list: one tile, one block and one t2 row. Its t5
// 8192-depth-block table repeats raw range word0; t4/t6 each have one word.
// No list truncation, success index or final RGB is editable. Other topology
// is not declared by this caller and remains a separate source obligation.
// Source-equivalent private transport: keep both independent t31 gate computations.
// Only the second total integer result crosses the call boundary; actual RGBA remains separate.
// No gate is replaced by zero, no qualification is removed, and no GPU lowering/effect is claimed.
qcm_F586ProbeEnergy f586s_packet_gate_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, uint t31_packet_issue, float4 t31_rgba, qcm_F586PVec3 t32_rgb) {
    qcm_F586ProbeEnergy r = (qcm_F586ProbeEnergy)0;r.issues=material.issues|plan.issues|t31_packet_issue;
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    if ((material.raw_r8.z&0x100000u)!=0u||material.film_amount!=0.0||(material.runtime_flags&1u)!=0u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    // F8507..8515 consumes BA, not the unconsumed RG of this t31 request.
    if (!qcm_f586p_finite2(t31_rgba.zw)||!qcm_f586p_finite3(material.f0)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float3 v7258 = t31_rgba.z*material.f0;
    r.energy.specular=v7258+((float3)(t31_rgba.w));
    if (!qcm_f586p_finite3(v7258)||!qcm_f586p_finite3(r.energy.specular)) {
        r.issues=qcm_f586p_nonfinite;return r;
    }
    precise float v7264 = t31_rgba.z+t31_rgba.w;
    if (!qcm_f586p_finite(v7264)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v7264==0.0) {r.issues=qcm_f586p_domain;return r;}
    if (plan.h_required) {
        r.issues=qcm_f586p_gate(t32_rgb.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite3(t32_rgb.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float3 v7271 = t32_rgb.value-((float3)(0.5));
        precise float3 v7274 = ((float3)(1.0))-material.f0;
        precise float3 v7277 = material.f0*4.0;precise float3 v7278 = v7277*v7274;
        precise float3 v7279 = v7278*v7271;precise float3 v7286 = v7279+r.energy.specular;
        if (!qcm_f586p_finite3(v7271)||!qcm_f586p_finite3(v7274)||!qcm_f586p_finite3(v7277)||
            !qcm_f586p_finite3(v7278)||!qcm_f586p_finite3(v7279)||!qcm_f586p_finite3(v7286)) {
            r.issues=qcm_f586p_nonfinite;return r;
        }
        r.energy.specular=clamp(v7286,((float3)(0.0)),((float3)(1.0)));
    }
    precise float v7296 = 1.0/v7264;r.multiscatter7297=v7296+-1.0;
    precise float v7298 = max(r.energy.specular.y,r.energy.specular.z);
    r.maximum7299=max(r.energy.specular.x,v7298);
    precise float v7300 = 1.0-r.maximum7299;
    r.energy.remainder=v7300;
    if (!qcm_f586p_finite(v7296)||!qcm_f586p_finite(r.multiscatter7297)||
        !qcm_f586p_finite(v7300)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.computed=1u;return r;
}

qcm_F586ProbeEnergy f586s_packet_gate_sample_energy(qcm_SkinLightMaterial material, qcm_F586ProbeEnergyPlan plan, Texture2D<float4> t31, Texture2D<float4> t32, SamplerState s3, qcm_F586PGate t31_gate, qcm_F586PGate t32_gate) {
    qcm_F586ProbeEnergy r = (qcm_F586ProbeEnergy)0;r.issues=material.issues|plan.issues;
    if (plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    r.issues=qcm_f586p_gate(t31_gate);if (r.issues!=0u) {return r;}
    precise float4 rgba = t31.SampleLevel(s3, plan.t31_uv, 0.0);
    qcm_F586PVec3 h_sample = (qcm_F586PVec3)0;
    if (plan.h_required) {
        r.issues=qcm_f586p_gate(t32_gate);if (r.issues!=0u) {return r;}
        precise float3 h_rgb = t32.SampleLevel(s3, plan.t32_uv, 0.0).xyz;
        h_sample=qcm_F586PVec3_make(t32_gate,h_rgb);
    }
    uint t31_packet_issue = qcm_f586p_gate(t31_gate);
    return f586s_packet_gate_energy(material,plan,t31_packet_issue,rgba,h_sample);
}

qcm_F586PostReflection f586s_probe_reflection(Surface s, qcm_SkinLightMaterial material, qcm_F586PostSH sh, qcm_F586PostAttenuation attenuation, qcm_SkinLightView view, qcm_F586PostNormal normal, qcm_F586PostEnvironment environment, qcm_F586PFrame reconstructed, qcm_F586PGate scene) {
    qcm_F586PostReflection r = (qcm_F586PostReflection)0;
    qcm_F586PGate authored = qcm_F586PGate_make(1u,1u,1u); // this explicit parameter/record producer, not native readiness
    qcm_F586ProbeEnergyPlan plan = qcm_f586probe_energy_plan(material,sh,view);
    qcm_F586ProbeEnergy energy = f586s_packet_gate_sample_energy(material,plan,brdf_energy_texture,f586_h_lut_texture,brdf_energy_sampler,
        qcm_F586PGate_make((file_f586s_brdf_ready()),(file_f586s_brdf_ready()),2u),
        qcm_F586PGate_make((file_f586_h_ready()),(file_f586_h_ready()),2u));
    qcm_F586ProbeSeed seed = qcm_f586probe_seed(material,sh,attenuation,energy,
        qcm_F586PVec4_make(scene,params.f586s_reflection_scene384),
        qcm_F586PVec2_make(scene,params.f586s_reflection_scene383_zw),qcm_F586PWord_make(authored,params.f586s_probe_class));
    r.issues=seed.issues;
    if (seed.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}
    qcm_F586ProbeCursor cursor = (qcm_F586ProbeCursor)0;qcm_F586ProbeClassSample unused_class = (qcm_F586ProbeClassSample)0;qcm_F586ProbeRGB unused_rgb = (qcm_F586ProbeRGB)0;
    if (seed.direct7362||!seed.probes7969) {return qcm_f586probe_tail(seed,qcm_F586PWord_make(authored,params.f586s_probe_class),unused_class,unused_rgb,cursor);}
    // Class3 must acquire its own original t122/t1/t81 contracts. Existing
    // preview forward depth / pre-opaque black scene colour do not prove them.
    if (params.f586s_probe_class==3u) {r.issues=qcm_f586p_unsupported;return r;}
    precise float2 screen = reconstructed.scaled_pixel123_124;
    qcm_F586PWord absent_word = (qcm_F586PWord)0;
    qcm_F586ProbeSSRPlan ssr_plan = qcm_f586probe_ssr_plan(qcm_F586PScalar_make(scene,params.f586s_reflection_scene235_y),
        qcm_F586PWord_make(authored,environment.flags3891),qcm_F586PWord_make(scene,asuint(params.f586s_reflection_scene234_x)),absent_word,absent_word,absent_word);
    r.issues=ssr_plan.issues;if (ssr_plan.computed!=1u) {r.issues|=qcm_f586p_missing;}
    if (r.issues!=0u) {return r;}if (ssr_plan.required) {r.issues=qcm_f586p_unsupported;return r;}
    qcm_F586ProbeSSR ssr = qcm_f586probe_ssr_load(ssr_plan,qcm_F586PGate_make(0u,0u,0u),((float4)(0)),qcm_F586PWord_make(authored,environment.flags3891));
    qcm_F586ProbeTile tile = qcm_f586probe_tile(qcm_F586PVec2_make(authored,screen),qcm_F586PScalar_make(authored,s.fragment_position.w),
        qcm_F586PWord4_make(authored,uint4(1u, 1u, 0u, 0u)),qcm_F586PVec2_make(authored,params.f586s_probe_scene69_zw),
        qcm_F586PVec3_make(authored,params.f586s_probe_scene56_xzw),qcm_F586PScalar_make(authored,params.f586s_probe_scene44_z),
        qcm_F586PWord_make(authored,1u),qcm_F586PWord4_make(authored,uint4(0u, 0u, 1u, 1u)));
    qcm_F586ProbeScalar gain = qcm_f586probe_layer_gain(qcm_F586PWord_make(authored,environment.flags3891),
        qcm_F586PWord_make(authored,environment.height3974),qcm_F586PScalar_make(authored,reconstructed.position281_283_285.z));
    qcm_F586ProbePoint direction = qcm_f586probe_direction(gain,qcm_F586PVec3_make(authored,view.reflection));
    qcm_F586ProbeRange range = qcm_f586probe_range(tile,qcm_F586PWord_make(authored,1u),qcm_F586PWord_make(authored,0u));
    cursor=qcm_f586probe_cursor_begin(range);
    qcm_F586ProbeFold fold = qcm_f586probe_fold_begin(authored);
    r.issues=tile.issues|gain.issues|direction.issues|range.issues|cursor.issues|fold.issues;
    if (r.issues!=0u) {return r;}
    if (params.f586s_probe_mask>1u||params.f586s_probe_excluded_mask>1u||tile.tile8011!=0u||range.first8071!=0u||range.last8073!=0u) {
        r.issues=qcm_f586p_unsupported;return r;
    }
    qcm_F586ProbeMaskRequest mask_request = qcm_f586probe_mask_request(range,cursor.block,qcm_F586PWord_make(authored,environment.flags3891));
    qcm_F586ProbeMask mask = qcm_f586probe_mask(range,mask_request,qcm_F586PWord_make(authored,params.f586s_probe_mask),qcm_F586PWord_make(authored,params.f586s_probe_excluded_mask));
    qcm_F586ProbeDescriptorRequest selected = qcm_f586probe_descriptor(mask);
    r.issues=mask_request.issues|mask.issues|selected.issues;if (r.issues!=0u) {return r;}
    if (selected.present) {
        qcm_F586ProbeRawRow raw = (qcm_F586ProbeRawRow)0;raw.gate=authored;
        raw.words[0]=asuint(params.f586s_probe_origin.x);raw.words[1]=asuint(params.f586s_probe_origin.y);raw.words[2]=asuint(params.f586s_probe_origin.z);
        raw.words[3]=params.f586s_probe_row_flags;
        raw.words[4]=asuint(params.f586s_probe_positive.x);raw.words[5]=asuint(params.f586s_probe_positive.y);raw.words[6]=asuint(params.f586s_probe_positive.z);
        raw.words[7]=asuint(params.f586s_probe_scale);
        raw.words[8]=asuint(params.f586s_probe_negative.x);raw.words[9]=asuint(params.f586s_probe_negative.y);raw.words[10]=asuint(params.f586s_probe_negative.z);
        raw.words[11]=asuint(params.f586s_probe_amplitude);
        uint4 quat = asuint(params.f586s_probe_quaternion);
        raw.words[12]=quat.x;raw.words[13]=quat.y;raw.words[14]=quat.z;raw.words[15]=quat.w;
        uint4 p0 = asuint(params.f586s_probe_plane0);uint4 p1 = asuint(params.f586s_probe_plane1);
        uint4 p2 = asuint(params.f586s_probe_plane2);uint4 p3 = asuint(params.f586s_probe_plane3);
        uint4 p4 = asuint(params.f586s_probe_plane4);uint4 p5 = asuint(params.f586s_probe_plane5);
        raw.words[16]=p0.x;raw.words[17]=p0.y;raw.words[18]=p0.z;raw.words[19]=p0.w;
        raw.words[20]=p1.x;raw.words[21]=p1.y;raw.words[22]=p1.z;raw.words[23]=p1.w;
        raw.words[24]=p2.x;raw.words[25]=p2.y;raw.words[26]=p2.z;raw.words[27]=p2.w;
        raw.words[28]=p3.x;raw.words[29]=p3.y;raw.words[30]=p3.z;raw.words[31]=p3.w;
        raw.words[32]=p4.x;raw.words[33]=p4.y;raw.words[34]=p4.z;raw.words[35]=p4.w;
        raw.words[36]=p5.x;raw.words[37]=p5.y;raw.words[38]=p5.z;raw.words[39]=p5.w;
        raw.words[40]=params.f586s_probe_representation;raw.words[43]=params.f586s_probe_sg_selector;
        raw.words[44]=params.f586s_probe_sg_base0.x;raw.words[45]=params.f586s_probe_sg_base0.y;
        raw.words[46]=params.f586s_probe_sg_base1.x;raw.words[47]=params.f586s_probe_sg_base1.y;
        raw.words[48]=params.f586s_probe_sg_base2.x;raw.words[49]=params.f586s_probe_sg_base2.y;
        raw.words[50]=params.f586s_probe_sg_base3.x;raw.words[51]=params.f586s_probe_sg_base3.y;
        raw.words[52]=params.f586s_probe_sg_base4.x;raw.words[53]=params.f586s_probe_sg_base4.y;
        raw.words[54]=params.f586s_probe_sg_base5.x;raw.words[55]=params.f586s_probe_sg_base5.y;
        raw.words[56]=params.f586s_probe_sg_direction0.x;raw.words[57]=params.f586s_probe_sg_direction0.y;
        raw.words[64]=params.f586s_probe_sg_rgb0.x;raw.words[65]=params.f586s_probe_sg_rgb0.y;
        raw.words[58]=params.f586s_probe_sg_direction1.x;raw.words[59]=params.f586s_probe_sg_direction1.y;
        raw.words[66]=params.f586s_probe_sg_rgb1.x;raw.words[67]=params.f586s_probe_sg_rgb1.y;
        raw.words[60]=params.f586s_probe_sg_direction2.x;raw.words[61]=params.f586s_probe_sg_direction2.y;
        raw.words[68]=params.f586s_probe_sg_rgb2.x;raw.words[69]=params.f586s_probe_sg_rgb2.y;
        raw.words[62]=params.f586s_probe_sg_direction3.x;raw.words[63]=params.f586s_probe_sg_direction3.y;
        raw.words[70]=params.f586s_probe_sg_rgb3.x;raw.words[71]=params.f586s_probe_sg_rgb3.y;
        qcm_F586ProbeRawTransform transform = (qcm_F586ProbeRawTransform)0;transform.gate=authored;
        transform.words[0]=asuint(params.f586s_probe_transform.x);transform.words[1]=asuint(params.f586s_probe_transform.y);transform.words[2]=asuint(params.f586s_probe_transform.z);
        transform.words[3]=asuint(params.f586s_probe_basis0.x);transform.words[4]=asuint(params.f586s_probe_basis0.y);transform.words[5]=asuint(params.f586s_probe_basis0.z);
        transform.words[6]=asuint(params.f586s_probe_basis1.x);transform.words[7]=asuint(params.f586s_probe_basis1.y);transform.words[8]=asuint(params.f586s_probe_basis1.z);
        transform.words[9]=asuint(params.f586s_probe_basis2.x);transform.words[10]=asuint(params.f586s_probe_basis2.y);transform.words[11]=asuint(params.f586s_probe_basis2.z);
        transform.words[12]=asuint(params.f586s_probe_size.x);transform.words[13]=asuint(params.f586s_probe_size.y);transform.words[14]=asuint(params.f586s_probe_size.z);
        qcm_F586ProbePreload preload = qcm_f586probe_preload(selected,raw,transform,qcm_F586PWord_make(authored,1u),qcm_F586PWord_make(authored,0u));
        r.issues=preload.issues;if (r.issues!=0u) {return r;}
        if (preload.representation160!=255u) {
            qcm_F586ProbeGeometryRow geometry = qcm_f586probe_geometry_row(preload,raw,transform);
            qcm_F586ProbeRow row = qcm_f586probe_row(qcm_F586PWord_make(authored,preload.representation160),qcm_F586PWord_make(authored,preload.flags12),gain,fold,
                qcm_F586PVec3_make(authored,reconstructed.position281_283_285),qcm_F586PVec3_make(scene,params.f586s_camera6),qcm_F586PVec3_make(authored,preload.transform),
                geometry.basis,geometry.gate,qcm_F586PVec3_make(authored,preload.size48),qcm_F586PVec3_make(authored,preload.positive16),qcm_F586PVec3_make(authored,preload.negative32),
                qcm_F586PScalar_make(authored,geometry.scale28),qcm_F586PScalar_make(authored,preload.amplitude44),qcm_F586PScalar_make(authored,params.f586s_probe_scene240_y),qcm_F586PVec3_make(authored,normal.geometric));
            r.issues=geometry.issues|row.issues;if (r.issues!=0u) {return r;}
            if (row.accepted) {
                qcm_F586ProbeAcceptedRow accepted = qcm_f586probe_accepted_row(row,raw);
                precise float3 center = accepted.origin0+params.f586s_camera6; // original mandatory center arithmetic
                r.issues=accepted.issues;if (r.issues!=0u) {return r;}
                if (accepted.sg172!=0u&&params.f586s_probe_scene408_x!=0u) {
                    // Exact original branch F9702..9707; representation160 does
                    // not select the SG path, unlike the non-SG array/child path.
                    qcm_F586ProbeSGActual actual_sg = qcm_f586probe_sample_sg(raw,accepted,
                        qcm_F586PVec3_make(authored,row.position8282),qcm_F586PVec3_make(authored,direction.value),
                        qcm_F586PVec3_make(authored,reconstructed.position281_283_285),qcm_F586PVec3_make(authored,material.normal),
                        qcm_F586PScalar_make(authored,material.roughness_filtered),qcm_F586PScalar_make(authored,geometry.scale28),
                        qcm_F586PScalar_make(authored,sh.probe_limit7212),qcm_F586PScalar_make(scene,params.f586s_scene30_xy.x),
                        f586_sg_angular_texture,f586_sg_roughness_texture,f586_sg_angular_sampler,
                        qcm_F586PGate_make((file_f586s_sg_angular_ready()),(file_f586s_sg_angular_ready()),2u),
                        qcm_F586PGate_make((file_f586s_sg_roughness_ready()),(file_f586s_sg_roughness_ready()),2u));
                    fold=qcm_f586probe_fold(fold,actual_sg.rgb,row,qcm_F586PVec3_make(authored,actual_sg.point_value.value));
                    r.issues=actual_sg.issues|fold.issues;if (r.issues!=0u) {return r;}
                } else {
                    if (preload.representation160!=0u) {r.issues=qcm_f586p_unsupported;return r;}
                    qcm_F586ProbeHit hit = qcm_f586probe_hit(authored,qcm_F586PWord_make(authored,accepted.word0),qcm_F586PVec3_make(authored,row.position8282),qcm_F586PVec3_make(authored,direction.value),qcm_F586PVec3_make(authored,center),accepted.planes,authored);
                    uint4 env_view = engine_preparation_probe_environment_view_info();
                    if (env_view.x==0u||env_view.y!=env_view.x||env_view.z!=1u||env_view.w!=1u) {r.issues=qcm_f586p_domain;return r;}
                    precise float3 base = params.f586s_probe_env_base;precise float3 span = abs(params.f586s_probe_env_u)*0.5+abs(params.f586s_probe_env_v)*0.5;
                    if (!qcm_f586p_finite3(base)||!qcm_f586p_finite3(span)||any(base-span<((float3)(0)))||any(base+span>((float3)(1)))) {r.issues=qcm_f586p_domain;return r;}
                    precise float4 scene240 = float4(params.f586s_probe_scene240_x, params.f586s_probe_scene240_y, float(env_view.x), 1.0/float(env_view.x));
                    qcm_F586ProbeArrayPlan array_plan = qcm_f586probe_array_plan(hit,authored,qcm_F586PWord_make(authored,preload.representation160),qcm_F586PWord_make(authored,accepted.sg172),
                        qcm_F586PWord_make(authored,params.f586s_probe_scene408_x),qcm_F586PWord_make(authored,preload.flags12),qcm_F586PScalar_make(authored,1.0-material.roughness_filtered),
                        qcm_F586PVec3_make(authored,row.position8282),qcm_F586PVec3_make(authored,center),qcm_F586PVec4_make(authored,accepted.quaternion48),qcm_F586PVec4_make(authored,scene240));
                    qcm_F586ProbeRGB actual_rgb = qcm_f586probe_sample_array(array_plan,engine_preparation_probe_environment,engine_preparation_probe_s5,
                        env_view,authored,qcm_F586PScalar_make(authored,geometry.scale28),qcm_F586PScalar_make(authored,sh.probe_limit7212),qcm_F586PScalar_make(scene,params.f586s_scene30_xy.x));
                    fold=qcm_f586probe_fold(fold,actual_rgb,row,qcm_F586PVec3_make(authored,hit.point8856));
                    r.issues=hit.issues|array_plan.issues|actual_rgb.issues|fold.issues;if (r.issues!=0u) {return r;}
                }
            }
        }
    }
    // The full one-word mask was consumed even if the row skipped/rejected.
    cursor=qcm_f586probe_cursor_next(range,cursor,selected.rest);
    qcm_F586ProbeRGB mixed = qcm_f586probe_ssr_mix(fold,qcm_F586PWord_make(authored,environment.flags3891),ssr,
        qcm_F586PVec2_make(scene,float2(params.f586s_probe_scene235_x, params.f586s_reflection_scene235_y)),qcm_F586PScalar_make(authored,material.roughness_filtered));
    return qcm_f586probe_tail(seed,qcm_F586PWord_make(authored,params.f586s_probe_class),unused_class,mixed,cursor);
}

// Explicit origin1 preview descriptor row; assets and material identity stay caller-owned.
qcm_SkinLocalRow f586s_local_row(uint media_height) {
    return qcm_SkinLocalRow_make(params.f586s_local_input_mode,params.f586s_local_row_flags,params.f586s_local_entity_flags,params.f586s_local_shadow_word,media_height,params.f586s_local_rgb,params.f586s_local_centre,params.f586s_local_axis,params.f586s_local_radius,params.f586s_local_padding,params.f586s_local_smoothness_multiplier,params.f586s_local_entity_shadow_scale,params.f586s_local_far_fade);
}
// Parameter-dependent model consumer, after the real bindings.
float3 f586s_parameter_shade(Surface s, F586SAttributes a, bool scene) {
    if (a.profile==0u) {return f586s_legacy_engine_shade(s,a.legacy,scene);}
    if (a.profile!=1u||a.issues!=0u) {discard;}
    precise float3 colour = a.mrt.target0.rgb;
    // Explicit F32 preview with spatial SSS disabled: retain both original S/D
    // packets, then use the proved sqrt(Cd) recomposition without a spatial filter.
    // Original MRT/aux/SSS formulas and the enabled per-sample resolve are unchanged.
    if (params.f586s_sss_enable==0u && a.mrt.deferred) {
        colour=colour+a.mrt.target1.rgb*sqrt(a.material.diffuse);
    }
    if (!qcm_skin_lighting_finite3(colour)) {discard;}
    return colour;
}
