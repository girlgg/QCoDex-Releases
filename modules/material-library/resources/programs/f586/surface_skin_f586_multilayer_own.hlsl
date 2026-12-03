// Complete value records and forward-used function declarations.
struct F586MCollected { qcm_F586MResult result; float4 prefix_r5; };
struct F586MAssetGates { qcm_F586MGate gate_tex; qcm_F586MGate colour; qcm_F586MGate normal; qcm_F586MGate side; };
struct SkinF586MSampleAddress {
    uint issues; uint2 pixel; uint2 grid; uint word; bool eligible;
};
struct SkinF586MMrtOutput {
    float3 specular : SV_Target0;
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
uint file_f586m_raw_ready();
uint file_f586m_brdf_ready();
uint file_f586_h_ready();
uint file_f586m_noise_ready();
uint file_f586m_r5_ready();
uint4 file_f586m_assets_l0();
uint4 file_f586m_assets_l1();
uint4 file_f586m_assets_l2();
F586MCollected F586MCollected_make(qcm_F586MResult result, float4 prefix_r5);
F586MAssetGates F586MAssetGates_make(qcm_F586MGate gate_tex, qcm_F586MGate colour, qcm_F586MGate normal, qcm_F586MGate side);
qcm_F586MSample f586m_sample_endpoint(float4 value, qcm_F586MGate asset, qcm_F586MGate sampling, qcm_F586MGate sampler_gate_value, qcm_F586MGate quad, uint resource_id, uint offset, uint k, uint sampler_register, float2 uv);
F586MCollected f586m_collect(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count, F586MAssetGates assets[3], qcm_F586MGate sampling, qcm_F586MGate sampler9, qcm_F586MGate sampler11, qcm_F586MGate quad, qcm_F586MWord raw_r8_y);
qcm_F586PGate f586m_pg(uint4 t);
qcm_F586MGate f586m_mg(uint4 t);
qcm_F586MGate f586m_asset(uint v);
F586MAttributes f586m_evaluate_own(Surface s);
F586MAttributes evaluate_material(Surface s);
SkinF586MSampleAddress f586m_sss_replay_address(Surface s);
qcm_SkinLocalRow f586m_local_row(uint media_height);
uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
uint f586_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
uint f586_status_or(uint word,uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word],flags,previous); return previous; }
// Current file validity and uploaded source mips replace CPU proof parameters.
uint file_f586m_raw_ready() { return select(engine_source_record_validated(), 1u, 0u); }
uint file_f586m_brdf_ready() { return select(engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain(), 1u, 0u); }
uint file_f586_h_ready() { return select(engine_f586_h_lut_has_source_mip(0u) && engine_f586_h_lut_has_source_mip_chain(), 1u, 0u); }
uint file_f586m_noise_ready() { return select(engine_f586m_noise_has_source_mip(0u) && engine_f586m_noise_has_source_mip_chain(), 1u, 0u); }
uint file_f586m_r5_ready() { return select(engine_f586m_prefix_r5_has_source_mip(0u), 1u, 0u); }
uint4 file_f586m_assets_l0() { return uint4(select(engine_f586m_l0_gate_has_source_mip(0u), 1u, 0u), select(engine_f586m_l0_color_has_source_mip(0u), 1u, 0u), select(engine_f586m_l0_normal_has_source_mip(0u), 1u, 0u), select(engine_f586m_l0_side_has_source_mip(0u), 1u, 0u)); }
uint4 file_f586m_assets_l1() { return uint4(select(engine_f586m_l1_gate_has_source_mip(0u), 1u, 0u), select(engine_f586m_l1_color_has_source_mip(0u), 1u, 0u), select(engine_f586m_l1_normal_has_source_mip(0u), 1u, 0u), select(engine_f586m_l1_side_has_source_mip(0u), 1u, 0u)); }
uint4 file_f586m_assets_l2() { return uint4(select(engine_f586m_l2_gate_has_source_mip(0u), 1u, 0u), select(engine_f586m_l2_color_has_source_mip(0u), 1u, 0u), select(engine_f586m_l2_normal_has_source_mip(0u), 1u, 0u), select(engine_f586m_l2_side_has_source_mip(0u), 1u, 0u)); }
// Bounded own f586 input/loop child. Strict tagged Log is approved; later whole consumers remain incomplete.
// Registered private source caller when this candidate is applied; strict transmission does not complete later material consumers.
// Consume only after its TOML/provider/actual Native resource closure is completed.
// All actual hardware samples below precede plan-failure rejection or varying discard.
// Libraries never fill free sampled RGB or transmission packets.

F586MCollected F586MCollected_make(qcm_F586MResult result, float4 prefix_r5) { F586MCollected result_struct = {result, prefix_r5}; return result_struct; }

F586MAssetGates F586MAssetGates_make(qcm_F586MGate gate_tex, qcm_F586MGate colour, qcm_F586MGate normal, qcm_F586MGate side) { F586MAssetGates result_struct = {gate_tex, colour, normal, side}; return result_struct; }
qcm_F586MSample f586m_sample_endpoint(float4 value, qcm_F586MGate asset, qcm_F586MGate sampling, qcm_F586MGate sampler_gate_value, qcm_F586MGate quad, uint resource_id, uint offset, uint k, uint sampler_register, float2 uv) {
    qcm_F586MSample r = (qcm_F586MSample)0;r.gate=sampling;r.asset_gate=asset;r.sampler_gate=sampler_gate_value;r.quad_gate=quad;r.resource_id=resource_id;r.offset=offset;r.layer=k;r.sampler_register=sampler_register;r.uv=uv;r.value=value;return r;
}
F586MCollected f586m_collect(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count, F586MAssetGates assets[3], qcm_F586MGate sampling, qcm_F586MGate sampler9, qcm_F586MGate sampler11, qcm_F586MGate quad, qcm_F586MWord raw_r8_y) {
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
        precise float4 gate_value = sample_f586m_l0_gate(gate_uv);
        samples[0].gate_sample=f586m_sample_endpoint(gate_value,assets[0].gate_tex,sampling,sampler11,quad,81u,332u,0u,11u,gate_uv);
        if ((raws[0].words[0].y&8192u)!=0u) {
            if ((raws[0].words[0].x&128u)!=0u) {
                precise float4 value = sample_f586m_l0_color(uv);
                samples[0].colour=f586m_sample_endpoint(value,assets[0].colour,sampling,sampler9,quad,71u,300u,0u,9u,plan.uv);
            }
            if ((raws[0].words[0].x&256u)!=0u) {
                precise float4 value = sample_f586m_l0_normal(uv);
                samples[0].normal=f586m_sample_endpoint(value,assets[0].normal,sampling,sampler9,quad,72u,304u,0u,9u,plan.uv);
            }
            if ((raws[0].words[0].x&507904u)!=0u) {
                precise float4 value = sample_f586m_l0_side(uv);
                samples[0].side=f586m_sample_endpoint(value,assets[0].side,sampling,sampler11,quad,78u,328u,0u,11u,plan.uv);
            }
        }
    }
    if (count.value>1u) {
        qcm_F586MPlan plan = prepared.plans[1];
        // Safety-only address on failed varying plan. It never changes computed0.
        precise float2 uv = select(plan.computed==1u, plan.uv, ((float2)(0.0)));
        precise float2 gate_uv = select(qcm_f586m_finite2(runtime.texcoords0.value), runtime.texcoords0.value, ((float2)(0.0)));
        precise float4 gate_value = sample_f586m_l1_gate(gate_uv);
        samples[1].gate_sample=f586m_sample_endpoint(gate_value,assets[1].gate_tex,sampling,sampler11,quad,97u,536u,1u,11u,gate_uv);
        if ((raws[1].words[0].y&8192u)!=0u) {
            if ((raws[1].words[0].x&128u)!=0u) {
                precise float4 value = sample_f586m_l1_color(uv);
                samples[1].colour=f586m_sample_endpoint(value,assets[1].colour,sampling,sampler9,quad,87u,504u,1u,9u,plan.uv);
            }
            if ((raws[1].words[0].x&256u)!=0u) {
                precise float4 value = sample_f586m_l1_normal(uv);
                samples[1].normal=f586m_sample_endpoint(value,assets[1].normal,sampling,sampler9,quad,88u,508u,1u,9u,plan.uv);
            }
            if ((raws[1].words[0].x&507904u)!=0u) {
                precise float4 value = sample_f586m_l1_side(uv);
                samples[1].side=f586m_sample_endpoint(value,assets[1].side,sampling,sampler11,quad,94u,532u,1u,11u,plan.uv);
            }
        }
    }
    if (count.value>2u) {
        qcm_F586MPlan plan = prepared.plans[2];
        // Safety-only address on failed varying plan. It never changes computed0.
        precise float2 uv = select(plan.computed==1u, plan.uv, ((float2)(0.0)));
        precise float2 gate_uv = select(qcm_f586m_finite2(runtime.texcoords0.value), runtime.texcoords0.value, ((float2)(0.0)));
        precise float4 gate_value = sample_f586m_l2_gate(gate_uv);
        samples[2].gate_sample=f586m_sample_endpoint(gate_value,assets[2].gate_tex,sampling,sampler11,quad,113u,740u,2u,11u,gate_uv);
        if ((raws[2].words[0].y&8192u)!=0u) {
            if ((raws[2].words[0].x&128u)!=0u) {
                precise float4 value = sample_f586m_l2_color(uv);
                samples[2].colour=f586m_sample_endpoint(value,assets[2].colour,sampling,sampler9,quad,103u,708u,2u,9u,plan.uv);
            }
            if ((raws[2].words[0].x&256u)!=0u) {
                precise float4 value = sample_f586m_l2_normal(uv);
                samples[2].normal=f586m_sample_endpoint(value,assets[2].normal,sampling,sampler9,quad,104u,712u,2u,9u,plan.uv);
            }
            if ((raws[2].words[0].x&507904u)!=0u) {
                precise float4 value = sample_f586m_l2_side(uv);
                samples[2].side=f586m_sample_endpoint(value,assets[2].side,sampling,sampler11,quad,110u,736u,2u,11u,plan.uv);
            }
        }
    }
    precise float4 r5 = ((float4)(0));
    if ((raw_r8_y.value&6u)==6u) {precise float2 safe_uv = select(qcm_f586m_finite2(runtime.texcoords0.value), runtime.texcoords0.value, ((float2)(0)));r5=sample_f586m_prefix_r5(safe_uv);}
    // Generated sample_* has a disabled-texturing fallback. It is never an accepted
    // own material sample. Reject only after the original implicit sampling sites.
    if (frame.light_count.y==0u) {return F586MCollected_make(qcm_f586m_fail_result(qcm_F586M_QUALIFICATION),r5);}
    if (prepared.issues!=0u||prepared.computed!=1u) {return F586MCollected_make(qcm_f586m_fail_result(prepared.issues|select(prepared.computed!=1u, qcm_F586M_QUALIFICATION, 0u)),r5);}
    qcm_F586MScalar scene_y = qcm_F586MScalar_make(runtime.scene30.gate,runtime.scene30.value.y);
    return F586MCollected_make(qcm_f586m_layers(raws,prepared.plans,samples,count,runtime.colour,scene_y,raw_r8_y),r5);
}

qcm_F586PGate f586m_pg(uint4 t) {return qcm_F586PGate_make(t.x,select(t.z==1u, t.y, 0u),t.z);}
qcm_F586MGate f586m_mg(uint4 t) {return qcm_F586MGate_make(t.x,select(t.z==1u, t.y, 0u),t.z);}
qcm_F586MGate f586m_asset(uint v) {return qcm_F586MGate_make(v,v,2u);}
F586MAttributes f586m_evaluate_own(Surface s) {
    F586MAttributes a = (F586MAttributes)0;a.profile=params.f586m_profile;
    // Authored preview screen adapter; original camera/native reconstruction is unverified.
    uint preview_screen_issues = 0u;precise float2 preview_camera8 = params.f586m_camera8_zw;
    if (params.f586m_screen_input_mode==1u) {
        uint2 actual_viewport = engine_viewport_extent();
        if (any(actual_viewport==((uint2)(0u)))) {preview_screen_issues=qcm_F586M_DOMAIN;}
        else {preview_camera8=((float2)(1.0))/((float2)(actual_viewport));}
    } else if (params.f586m_screen_input_mode!=0u) {preview_screen_issues=qcm_F586M_DOMAIN;}

    qcm_F586PGate pg = f586m_pg(params.f586m_scope_tags);
    qcm_F586PScope scope = qcm_f586p_scope(qcm_F586PScopeInputs_make(qcm_F586PWord4_make(pg,params.f586m_pipeline),qcm_F586PWord4_make(pg,params.f586m_t24_786448),qcm_F586PWord4_make(pg,params.f586m_t24_786464),qcm_F586PWord4_make(pg,params.f586m_t24_786480),qcm_F586PWord4_make(pg,params.f586m_t0_instance_bits),qcm_F586PWord4_make(pg,params.f586m_t24_entity_4194304),qcm_F586PWord4_make(pg,params.f586m_t24_entity_4194320),qcm_F586PWord4_make(pg,params.f586m_t24_entity_4194336)));
    qcm_F586PGate gg = f586m_pg(params.f586m_geometry_tags);
    qcm_F586PFrame reconstructed = qcm_f586p_frame(qcm_F586PVec2_make(gg,s.fragment_position.xy),qcm_F586PScalar_make(gg,params.f586m_camera9_x),qcm_F586PVec3_make(gg,params.f586m_selfvis),qcm_F586PWord_make(gg,select(s.front_facing, 1u, 0u)),qcm_F586PVec2_make(gg,preview_camera8),qcm_F586PVec3_make(gg,params.f586m_scene134),qcm_F586PVec3_make(gg,params.f586m_scene135),qcm_F586PVec3_make(gg,params.f586m_scene136),qcm_F586PScalar_make(gg,s.fragment_position.w));
    qcm_F586PGate pattern_gate = f586m_pg(params.f586m_frame_pattern_tags);
    qcm_F586PGate raw_prefix_gate = qcm_F586PGate_make((file_f586m_raw_ready()),(file_f586m_raw_ready()),2u);
    qcm_F586PFrameOverride frame_pattern = qcm_f586p_frame_override(qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),scope,qcm_F586PVec2_make(gg,s.fragment_position.xy*params.f586m_camera9_x),qcm_F586PVec2_make(gg,preview_camera8),qcm_F586PWord_make(pattern_gate,params.f586m_frame_t8_flags316),qcm_F586PWord_make(pattern_gate,params.f586m_frame_t8_word318),qcm_F586PVec4_make(pattern_gate,params.f586m_scene22),qcm_F586PScalar_make(pattern_gate,params.f586m_scene504_z),qcm_F586PVec4_make(pattern_gate,params.f586m_scene21));
    qcm_F586PNoisePlan noise_plan = qcm_f586p_noise_plan(qcm_F586PVec2_make(gg,s.fragment_position.xy),qcm_F586PScalar_make(gg,params.f586m_camera9_x),qcm_F586PScalar_make(gg,params.f586m_scene39_z));
    uint4 noise_view = engine_f586m_noise_view_info();
    // The original four real Loads precede local material sampling. Failed plans
    // may use safety coordinates only; their values never become qualified.
    float noise_values[4] = {(float)0, (float)0, (float)0, (float)0};
    {
        uint k = 0u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586m_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 1u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586m_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 2u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586m_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    {
        uint k = 3u;
        int3 address = select(noise_plan.computed==1u, noise_plan.coords[k], ((int3)(0)));
        noise_values[k]=f586m_noise_texture.Load(int4(address.xy, address.z, 0)).r;
        }
    uint prelude_issues = scope.issues|reconstructed.issues|noise_plan.issues|preview_screen_issues;
    if ((file_f586m_noise_ready())!=1u || any(noise_view!=uint4(128u, 128u, 64u, 1u))) {prelude_issues|=qcm_F586M_MISSING;}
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
    qcm_F586MRaw raws[3] = {(qcm_F586MRaw)0, (qcm_F586MRaw)0, (qcm_F586MRaw)0};qcm_F586MInstance instances[3] = {(qcm_F586MInstance)0, (qcm_F586MInstance)0, (qcm_F586MInstance)0};F586MAssetGates assets[3] = {(F586MAssetGates)0, (F586MAssetGates)0, (F586MAssetGates)0};
    qcm_F586MGate raw_gate = qcm_F586MGate_make((file_f586m_raw_ready()),(file_f586m_raw_ready()),2u);
    raws[0].gate=raw_gate;raws[0].layer=0u;raws[0].record_layers=params.f586m_source_layers;
    raws[0].words[0]=params.f586m_l0_r85;
    raws[0].words[1]=params.f586m_l0_r86;
    raws[0].words[2]=params.f586m_l0_r87;
    raws[0].words[3]=params.f586m_l0_r88;
    raws[0].words[4]=params.f586m_l0_r89;
    raws[0].words[5]=params.f586m_l0_r90;
    raws[0].words[6]=params.f586m_l0_r91;
    raws[0].words[7]=params.f586m_l0_r92;
    raws[0].words[8]=params.f586m_l0_r93;
    raws[0].words[9]=params.f586m_l0_r95;
    instances[0]=qcm_F586MInstance_make(f586m_mg(params.f586m_t8_tags_l0),0u,scope.instance167,params.f586m_t8_flags_l0,params.f586m_t8_words_l0,params.f586m_t8_frame_l0);
    assets[0]=F586MAssetGates_make(f586m_asset((file_f586m_assets_l0()).x),f586m_asset((file_f586m_assets_l0()).y),f586m_asset((file_f586m_assets_l0()).z),f586m_asset((file_f586m_assets_l0()).w));
    raws[1].gate=raw_gate;raws[1].layer=1u;raws[1].record_layers=params.f586m_source_layers;
    raws[1].words[0]=params.f586m_l1_r85;
    raws[1].words[1]=params.f586m_l1_r86;
    raws[1].words[2]=params.f586m_l1_r87;
    raws[1].words[3]=params.f586m_l1_r88;
    raws[1].words[4]=params.f586m_l1_r89;
    raws[1].words[5]=params.f586m_l1_r90;
    raws[1].words[6]=params.f586m_l1_r91;
    raws[1].words[7]=params.f586m_l1_r92;
    raws[1].words[8]=params.f586m_l1_r93;
    raws[1].words[9]=params.f586m_l1_r95;
    instances[1]=qcm_F586MInstance_make(f586m_mg(params.f586m_t8_tags_l1),1u,scope.instance167,params.f586m_t8_flags_l1,params.f586m_t8_words_l1,params.f586m_t8_frame_l1);
    assets[1]=F586MAssetGates_make(f586m_asset((file_f586m_assets_l1()).x),f586m_asset((file_f586m_assets_l1()).y),f586m_asset((file_f586m_assets_l1()).z),f586m_asset((file_f586m_assets_l1()).w));
    raws[2].gate=raw_gate;raws[2].layer=2u;raws[2].record_layers=params.f586m_source_layers;
    raws[2].words[0]=params.f586m_l2_r85;
    raws[2].words[1]=params.f586m_l2_r86;
    raws[2].words[2]=params.f586m_l2_r87;
    raws[2].words[3]=params.f586m_l2_r88;
    raws[2].words[4]=params.f586m_l2_r89;
    raws[2].words[5]=params.f586m_l2_r90;
    raws[2].words[6]=params.f586m_l2_r91;
    raws[2].words[7]=params.f586m_l2_r92;
    raws[2].words[8]=params.f586m_l2_r93;
    raws[2].words[9]=params.f586m_l2_r95;
    instances[2]=qcm_F586MInstance_make(f586m_mg(params.f586m_t8_tags_l2),2u,scope.instance167,params.f586m_t8_flags_l2,params.f586m_t8_words_l2,params.f586m_t8_frame_l2);
    assets[2]=F586MAssetGates_make(f586m_asset((file_f586m_assets_l2()).x),f586m_asset((file_f586m_assets_l2()).y),f586m_asset((file_f586m_assets_l2()).z),f586m_asset((file_f586m_assets_l2()).w));
    qcm_F586MGate scope_m = qcm_F586MGate_make(select(scope.computed==1u, 1u, 0u),select(scope.issues==0u, 1u, 0u),params.f586m_scope_tags.z);
    qcm_F586MRuntime runtime = qcm_F586MRuntime_make(qcm_F586MVec2_make(f586m_mg(params.f586m_scene30_tags),params.f586m_scene30_xy),qcm_F586MScalar_make(f586m_mg(params.f586m_scene504_tags),params.f586m_scene504_w),qcm_F586MVec2_make(f586m_mg(params.f586m_sampling_tags),s.uv),qcm_F586MVec4_make(f586m_mg(params.f586m_color_tags),params.f586m_color),qcm_F586MWord_make(scope_m,scope.instance167),qcm_F586MWord_make(scope_m,select(scope.tint204, 1u, 0u)),qcm_F586MWord_make(scope_m,scope.selected_bits197_200.w),params.f586m_r77,raw_gate);
    // R5 is sampled by the collector after local sites and before varying guards.
    F586MCollected collected = f586m_collect(raws,instances,runtime,qcm_F586MWord_make(f586m_mg(params.f586m_runtime_count_tags),params.f586m_runtime_count),assets,f586m_mg(params.f586m_sampling_tags),f586m_mg(params.f586m_sampler9_tags),f586m_mg(params.f586m_sampler11_tags),f586m_mg(params.f586m_quad_tags),qcm_F586MWord_make(raw_gate,params.f586m_r8.y));
    qcm_F586MResult result = collected.result;
    // Actual samplers have all executed before this first varying entry return.
    qcm_F586PGate post_gate = f586m_pg(params.f586m_post_scene_tags);
    qcm_F586PGate result_gate = qcm_F586PGate_make(1u,1u,1u);
    qcm_F586PGate r5_tags = f586m_pg(params.f586m_sampling_tags);
    qcm_F586PGate r5_source = qcm_F586PGate_make((file_f586m_r5_ready()),(file_f586m_r5_ready()),2u);
    // Asset and same-UV/SamplerState/quad provenance are independent for original R5.
    uint r5_issues = qcm_f586p_gate(r5_source)|qcm_f586p_gate(r5_tags)|qcm_f586m_gate(f586m_mg(params.f586m_sampler11_tags))|qcm_f586m_gate(f586m_mg(params.f586m_quad_tags));
    qcm_F586PGate r5_gate = qcm_F586PGate_make(select(r5_issues==0u, 1u, 0u),select(r5_issues==0u, 1u, 0u),1u);
    qcm_F586PAffine affine = qcm_f586p_affine(qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r36),qcm_F586PScalar_make(post_gate,params.f586m_scene23_x),qcm_F586PVec2_make(pg,scope.entity184_185),qcm_F586PScalar_make(r5_gate,collected.prefix_r5.x));
    qcm_F586POverride overridden = qcm_f586p_override(qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),scope,qcm_F586PVec3_make(result_gate,result.carry.colour),qcm_F586PVec3_make(result_gate,result.carry.emission),qcm_F586PWord_make(post_gate,params.f586m_scene20_x),qcm_F586PVec3_make(pattern_gate,frame_pattern.rgb579),qcm_F586PScalar_make(pattern_gate,frame_pattern.weight582));
    qcm_F586PInstance instanced = qcm_f586p_instance(scope,overridden,qcm_F586PWord_make(raw_prefix_gate,params.f586m_r77.w));
    qcm_F586PGate overlay_gate = f586m_pg(params.f586m_overlay_tags);
    qcm_F586POverlayPlan overlay = qcm_f586p_overlay_plan(qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),scope,qcm_F586PScalar_make(overlay_gate,params.f586m_camera5_x),qcm_F586PWord_make(overlay_gate,params.f586m_scene248_z));
    qcm_F586PGate sg = f586m_pg(params.f586m_environment_tags);
    qcm_F586PClassPlan cp = qcm_f586p_class_plan(qcm_F586PScalar_make(sg,params.f586m_sh_red_x),qcm_F586PScalar_make(overlay_gate,params.f586m_camera5_x),qcm_F586PWord_make(sg,params.f586m_scene24_x),reconstructed);
    // The actual no-global-t81 request branch does not consume either absent endpoint.
    qcm_F586PScalar absent = (qcm_F586PScalar)0;
    qcm_F586PClass classification = qcm_f586p_class_finish(cp,absent,absent);
    qcm_F586PostBasis basis = qcm_f586_post_basis(gg,s.raw_world_normal,s.world_tangent,s.front_facing,reconstructed);
    qcm_F586PostNormal normal = qcm_f586_post_normal(result,qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),basis,s.front_facing);
    qcm_F586PostSurface surface = qcm_f586_post_surface(result,qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),instanced,normal,overlay,classification,qcm_F586PWord_make(sg,params.f586m_scene24_x),affine,qcm_F586PScalar_make(result_gate,result.carry.slot710));
    qcm_F586PostEnvironment environment = qcm_f586_post_environment(surface,qcm_F586PWord_make(sg,params.f586m_environment_word),qcm_F586PVec3_make(sg,params.f586m_camera6),reconstructed);
    qcm_F586PostVisibility visibility = qcm_f586_post_visibility(scope,environment,result,reconstructed,surface,qcm_F586PVec2_make(sg,params.f586m_scene726),qcm_F586PWord_make(sg,params.f586m_scene724_x));
    qcm_SkinLightView view = qcm_f586_post_view(gg,surface,away_view,negative_view);
    qcm_F586PostAttenuation attenuation = qcm_f586_post_attenuation(surface,normal,basis,qcm_F586PScalar_make(sg,params.f586m_scene42_y),qcm_F586PScalar_make(sg,params.f586m_selfvis_w),qcm_F586PScalar_make(sg,params.f586m_scalar77),view,qcm_F586PScalar_make(f586m_pg(params.f586m_scene30_tags),params.f586m_scene30_xy.y),qcm_F586PWord_make(sg,asuint(params.f586m_scene30_w)));
    // Mandatory source derivatives are collected at uniform entry control,
    // before the first varying entry return. Failed operand storage remains
    // unavailable. Origin1 accepts current preview derivatives, not native quad equivalence;
    // failed source operands still reject through their own computed/issues/finite checks.
    precise float3 object_x = ddx_coarse(s.model_position);precise float3 object_y = ddy_coarse(s.model_position);
    precise float2 uv_coarse_x = ddx_coarse(s.uv);precise float2 uv_coarse_y = ddy_coarse(s.uv);
    precise float2 uv_fine_x = ddx_fine(s.uv);precise float2 uv_fine_y = ddy_fine(s.uv);
    precise float3 geometric_x = ddx_coarse(normal.geometric);precise float3 geometric_y = ddy_coarse(normal.geometric);
    precise float nv_x = ddx_coarse(view.nv);precise float nv_y = ddy_coarse(view.nv);
    precise float4 fine_scaled = float4(params.f586m_camera9_z*uv_fine_x.x, params.f586m_camera9_z*uv_fine_x.y, params.f586m_camera9_z*uv_fine_y.x, uv_fine_y.y*params.f586m_camera9_z);
    uint issues = prelude_issues|frame_pattern.issues|result.issues|basis.issues|normal.issues|surface.issues|environment.issues|visibility.issues|attenuation.issues|view.issues;
    if (frame_pattern.computed!=1u||result.computed!=1u||basis.computed!=1u||normal.computed!=1u||surface.computed!=1u||environment.computed!=1u||visibility.computed!=1u||attenuation.computed!=1u) {issues|=qcm_F586M_QUALIFICATION;}
    issues|=qcm_f586p_gate(f586m_pg(params.f586m_full_quad_tags));
    if (!qcm_f586p_finite3(object_x)||!qcm_f586p_finite3(object_y)||!qcm_f586p_finite2(uv_coarse_x)||!qcm_f586p_finite2(uv_coarse_y)||!qcm_f586p_finite4(fine_scaled)||!qcm_f586p_finite3(geometric_x)||!qcm_f586p_finite3(geometric_y)||!qcm_f586p_finite(nv_x)||!qcm_f586p_finite(nv_y)) {issues|=qcm_F586M_NONFINITE;}
    a.issues=issues;a.carry=surface.carry;a.normal=normal;a.surface=surface;a.attenuation=attenuation;a.view=view;
    if (issues!=0u) {return a;}
    qcm_F586PGate lg = f586m_pg(params.f586m_lighting_tags);
    qcm_F586PGate cg = f586m_pg(params.f586m_camera9_tags);
    qcm_SkinLightScalar rough = qcm_skin_lighting_filtered_roughness(qcm_f586p_gate(cg)==0u,surface.ordinary_g,normal.geometric,geometric_x,geometric_y,params.f586m_camera9_z);
    a.material=qcm_f586_post_material(qcm_F586PWord4_make(raw_prefix_gate,params.f586m_r8),surface,environment,attenuation,rough);
    a.issues|=a.material.issues|rough.issues|qcm_f586p_gate(lg);
    if (!s.sample_index_available||s.sample_index>=4u||frame.light_count.z!=4u) {a.issues|=qcm_skin_lighting_issue_control;}
    qcm_F586PGate auxg = f586m_pg(params.f586m_aux_tags);
    a.aux=qcm_skin_lighting_screen_mfp(a.material,qcm_f586p_gate(auxg)==0u,surface.mfp,s.fragment_position.w,params.f586m_aux_camera8_z,params.f586m_scene133_z,params.scene273_x,params.f586m_scene273_y,result.carry.prior713);
    a.issues|=a.aux.issues;if (params.f586m_sss_enable>1u) {a.issues|=qcm_skin_lighting_issue_control;}
    if ((file_f586m_brdf_ready())!=1u||any(f586_query_2d(brdf_energy_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(brdf_energy_texture, 0u).z!=1u) {a.issues|=qcm_skin_lighting_issue_missing_input;}
    if (a.issues!=0u) {return a;}
    qcm_SkinLightUV view_uv = qcm_skin_lighting_view_lut_uv(view.nv,rough.value);
    a.issues|=view_uv.issues;if (a.issues!=0u) {return a;}
    precise float4 view_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(view_uv.value,engine_texture_metrics.values[31]), 0.0);
    qcm_SkinLightScalar frame_h = qcm_skin_lighting_frame_h(true,nv_x,nv_y,params.f586m_entity_e12,params.f586m_scene7_y,params.f586m_scene7_z);
    // Optional original SH producer; mode0 preserves the previous explicit
    // irradiance endpoint, mode1 computes it from authored primitive coefficients.
    if (params.f586m_sh_mode!=0&&params.f586m_sh_mode!=1) {a.issues|=qcm_skin_lighting_issue_control;return a;}
    precise float3 front_irradiance = params.f586m_front_irradiance;
    precise float3 back_irradiance = params.f586m_back_irradiance;
    precise float3 reflection_radiance = params.f586m_reflection_radiance;
    qcm_F586PostReflection reflection_result = (qcm_F586PostReflection)0;
    if (params.f586m_reflection_mode!=0&&params.f586m_reflection_mode!=1) {a.issues|=qcm_skin_lighting_issue_control;return a;}
    if (params.f586m_reflection_mode==1&&params.f586m_sh_mode!=1) {a.issues|=qcm_f586p_unsupported;return a;}
    if (params.f586m_sh_mode==1) {
        qcm_F586PostSH sh = qcm_f586_post_sh(surface,normal,attenuation,view,visibility,environment,
            qcm_F586PVec4_make(lg,float4(params.f586m_sh_red_x, params.f586m_sh_red_yzw)),
            qcm_F586PVec4_make(lg,params.f586m_sh_green),qcm_F586PVec4_make(lg,params.f586m_sh_blue),
            qcm_F586PScalar_make(f586m_pg(params.f586m_scene30_tags),params.f586m_scene30_xy.x),
            qcm_F586PWord_make(sg,asuint(params.f586m_scene30_w)),qcm_F586PWord_make(sg,params.f586m_scene724_x),
            qcm_F586PScalar_make(sg,params.f586m_scene724_w));
        a.issues|=sh.issues;if (sh.computed!=1u) {a.issues|=qcm_f586p_qualification;}
        if (a.issues!=0u) {return a;}
        front_irradiance=sh.front7232;back_irradiance=sh.back7236;
        if (params.f586m_reflection_mode==1&&(a.material.raw_r8.z&0x100000u)==0u) {
            qcm_F586PostReflectionPlan reflection_plan = qcm_f586_post_reflection_plan(a.material,sh,view.nv,true,view_sample);
            a.issues|=reflection_plan.issues;if (reflection_plan.computed!=1u) {a.issues|=qcm_f586p_qualification;}
            if (a.issues!=0u) {return a;}
            precise float3 h_sample = ((float3)(0.0));bool h_sample_provided = false;
            if (reflection_plan.h_required) {
                if ((file_f586_h_ready())!=1u||any(f586_query_2d(f586_h_lut_texture, 0).xy!=((uint2)(64u)))||f586_query_2d(f586_h_lut_texture, 0u).z!=7u) {
                    a.issues|=qcm_skin_lighting_issue_missing_input;return a;
                }
                // Original t31 and t32 both use s3. Alias has no private SamplerState symbol.
                h_sample=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(reflection_plan.h_uv,engine_texture_metrics.values[33]), 0.0).rgb;
                h_sample_provided=true;
            }
            reflection_result=qcm_f586_post_reflection_direct(a.material,reflection_plan,h_sample_provided,h_sample,
                qcm_F586PWord_make(lg,asuint(params.f586m_reflection_scene234_x)),
                qcm_F586PScalar_make(lg,params.f586m_reflection_scene235_y),
                qcm_F586PVec4_make(lg,params.f586m_reflection_scene384),
                qcm_F586PVec2_make(lg,params.f586m_reflection_scene383_zw));
            a.issues|=reflection_result.issues;if (reflection_result.computed!=1u) {a.issues|=qcm_f586p_qualification;}
            if (a.issues!=0u) {return a;}
            reflection_radiance=reflection_result.radiance9699;
        }
        // probe_limit7212 remains transported; nonempty probe/SG requests reject,
        // rather than consuming an invented texture or completed radiance.
    }
    qcm_SkinLightEntityResponse entity = qcm_skin_lighting_entity_response(true,surface.diffuse,view.nv,front_irradiance,a.material.emission,params.f586m_entity_k8,params.f586m_entity_k16,params.f586m_entity_color,params.f586m_entity48,params.f586m_scene7_x,frame_h);
    qcm_SkinLightAmbientInputs ai = qcm_SkinLightAmbientInputs_make(true,front_irradiance,back_irradiance,reflection_radiance,entity,true,view_sample);
    qcm_SkinLightAmbient ambient = (qcm_SkinLightAmbient)0;
    if (params.f586m_reflection_mode==1&&(a.material.raw_r8.z&0x100000u)==0u) {
        ambient=qcm_f586_post_ambient_reflection(a.material,view.nv,ai,reflection_result);
    } else {
        ambient=qcm_skin_lighting_ambient(a.material,view.nv,ai);
    }
    a.issues|=frame_h.issues|entity.issues|ambient.issues;
    if (a.issues!=0u) {return a;}
    qcm_F586PGate mg = f586m_pg(params.f586m_main_tags);qcm_F586PGate vg = f586m_pg(params.f586m_main_visibility_tags);
    qcm_SkinLightMainInputs mi = (qcm_SkinLightMainInputs)0;
    mi.provided=qcm_f586p_gate(mg)==0u;mi.direction=params.f586m_main_direction;mi.control_w=params.f586m_main_control_w;
    mi.radiance_rgb=params.f586m_main_radiance;mi.exposure=params.f586m_main_exposure;mi.width_normalization=params.f586m_main_width;mi.cap_threshold=params.f586m_main_cap;
    mi.smoothness_mode=params.f586m_main_smoothness_mode;mi.smoothness_multiplier=params.f586m_main_smoothness_multiplier;
    mi.visibility_provided=qcm_f586p_gate(vg)==0u;mi.visibility_rgb=params.f586m_main_visibility;
    // Source %6376 was produced by the actual scene724/weight inactive branch.
    mi.self_visibility_provided=visibility.computed==1u&&visibility.issues==0u;mi.self_visibility=visibility.visibility6376;mi.scene724_x=int(params.f586m_scene724_x);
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
            precise float3 h_fresnel_rgb = f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_fresnel_uv,engine_texture_metrics.values[33]), 0.0).rgb;
            h_fresnel=qcm_skin_lighting_main_h_fresnel(h_main_plan.fresnel,h_main_material.f0,true,h_fresnel_rgb);
            a.issues|=h_fresnel.issues;if (a.issues!=0u) {return a;}
            mi.t31_rgba=brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.t31_uv,engine_texture_metrics.values[31]), 0.0);mi.t31_sample_provided=true;
            h_energy_rgb=f586_h_lut_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(h_main_plan.h_energy_uv,engine_texture_metrics.values[33]), 0.0).rgb;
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
        mi.t31_rgba=brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(main_uv.value,engine_texture_metrics.values[31]), 0.0);mi.t31_sample_provided=true;
    }
    // Original raw late O5685 is distinct from ambient min(O5685,6543)=6668.
    // The bounded surface/environment/visibility producers reject every path
    // that could update O after the layer carry; attenuation has checked it finite.
    qcm_SkinLightMaterial main_material = a.material;
    main_material.occlusion=surface.carry.o;
    main=qcm_skin_lighting_main(main_material,view,ambient,mi);
    }
    qcm_F586PGate localg = f586m_pg(params.f586m_local_list_tags);
    uint local_issues = qcm_skin_lighting_local_list_issues(a.material,qcm_f586p_gate(localg)==0u,params.f586m_scene71_x);
    qcm_SkinLightMain local = (qcm_SkinLightMain)0;
    if (params.f586m_scene71_x!=0&&(a.material.raw_r8.x&0x10000000u)==0u) {
        qcm_SkinLocalRow row = f586m_local_row(environment.height3974);
        qcm_SkinLocalPlan plan = qcm_skin_lighting_local_plan(a.material,view,qcm_f586p_gate(localg)==0u,params.f586m_scene71_x,row,reconstructed.position281_283_285,surface.carry.o,mi.exposure,mi.self_visibility_provided,mi.self_visibility,mi.scene724_x);
        local_issues=plan.issues;
        local.issues=plan.issues;
        if (plan.issues==0u&&plan.light_active) {
            precise float4 energy_sample = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(plan.uv,engine_texture_metrics.values[31]), 0.0);
            local=qcm_skin_lighting_local_finish(a.material,ambient,plan,true,energy_sample);
        }
        local_issues|=local.issues;
    }
    qcm_SkinLightResponse lighting = qcm_skin_lighting_local_add(qcm_skin_lighting_combine(ambient,main,local_issues),local);
    qcm_F586PGate entityg = f586m_pg(params.f586m_entity_scale_tags);
    a.mrt=qcm_skin_lighting_terminal(a.material,lighting,a.aux,qcm_f586p_gate(entityg)==0u,params.f586m_entity_scale,environment.flags3891);
    a.issues|=main.issues|local_issues|lighting.issues|a.mrt.issues;
    return a;
}

F586MAttributes evaluate_material(Surface s) {return f586m_evaluate_own(s);}

// Registered own Side17 S/D and typed aux replay. Off has no producer/store.
static const uint f586m_sss_covered = 0x80000000u;
static const uint f586m_sss_d_valid = 0x40000000u;
static const uint f586m_sss_issue_replay_domain = 0x400000u;
static const uint f586m_sss_issue_competing_writer = 0x800000u;



// Software qualification precedes any storage side effect; read-only depth
// alone does not establish early fragment-store suppression. Device-Z is
// copied from the completed opaque sample, not reconstructed from linear R.
SkinF586MSampleAddress f586m_sss_replay_address(Surface s) {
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
        result.issues = f586m_sss_issue_replay_domain;
        return result;
    }
    result.pixel = ((uint2)(s.fragment_position.xy));
    result.grid = result.pixel * 2u + uint2(s.sample_index & 1u, s.sample_index >> 1u);
    result.word = result.grid.y * grid.x + result.grid.x;
    if (result.word >= f586_status_count()) {
        result.issues = f586m_sss_issue_replay_domain;
        return result;
    }
    precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(result.grid)), 0)).rg;
    result.eligible = qcm_skin_lighting_finite(pair.y) && pair.y == s.fragment_position.z;
    return result;
}

void fs_f586m_sss_preparation(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586m_profile != 1u || params.f586m_sss_enable != 1u) { return; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    F586MAttributes a = evaluate_material(s);
    F586MAttributes produced = a;
    SkinF586MSampleAddress address = f586m_sss_replay_address(s);
    if (address.issues != 0u || !address.eligible) { return; }
    uint old = f586_status_or(address.word, f586m_sss_covered | produced.issues);
    if ((old & f586m_sss_covered) != 0u) {
        // Two eligible skin invocations cannot silently race their aux stores.
        // An explicit issue rejects the cell, even if their colors look alike.
        f586_status_or(address.word, f586m_sss_issue_competing_writer);
        return;
    }
    if (produced.issues != 0u) { return; }
    engine_preparation_skin_aux[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.aux_write);
    if (produced.aux.write_albedo) {
        engine_preparation_skin_albedo[int3(((int2)(address.pixel)), int(sample_index))] = (produced.aux.albedo_write);
    }
}



SkinF586MMrtOutput fs_f586m_sss_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    if (params.f586m_profile != 1u || params.f586m_sss_enable != 1u) { discard; }
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    F586MAttributes a = evaluate_material(s);
    F586MAttributes produced = a;
    SkinF586MSampleAddress address = f586m_sss_replay_address(s);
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
        f586_status_or(address.word, f586m_sss_covered | produced.issues);
        output.specular = ((float3)(0.0));
        return output;
    }
    // D_VALID is never written by geometry or on a failed producer. Duplicate
    // replay writers remain unavailable; the later resolve observes the issue.
    uint old = f586_status_or(address.word, f586m_sss_d_valid);
    if ((old & f586m_sss_d_valid) != 0u) {
        f586_status_or(address.word, f586m_sss_issue_competing_writer);
        output.specular = ((float3)(0.0));
        return output;
    }
    output.specular = produced.mrt.target0.rgb;
    output.diffuse = produced.mrt.target1.rgb;
    return output;
}

// Explicit origin1 preview descriptor row; assets and material identity stay caller-owned.
qcm_SkinLocalRow f586m_local_row(uint media_height) {
    return qcm_SkinLocalRow_make(params.f586m_local_input_mode,params.f586m_local_row_flags,params.f586m_local_entity_flags,params.f586m_local_shadow_word,media_height,params.f586m_local_rgb,params.f586m_local_centre,params.f586m_local_axis,params.f586m_local_radius,params.f586m_local_padding,params.f586m_local_smoothness_multiplier,params.f586m_local_entity_shadow_scale,params.f586m_local_far_fade);
}
// Parameter-dependent model consumer, after the real bindings.
float3 f586m_parameter_shade(Surface s, F586MAttributes a, bool scene) {
    if (a.profile==0u) {return f586m_legacy_engine_shade(s,a.legacy,scene);}
    if (a.profile!=1u||a.issues!=0u) {discard;}
    precise float3 colour = a.mrt.target0.rgb;
    // Explicit F32 preview with spatial SSS disabled: retain both original S/D
    // packets, then use the proved sqrt(Cd) recomposition without a spatial filter.
    // Original MRT/aux/SSS formulas and the enabled per-sample resolve are unchanged.
    if (params.f586m_sss_enable==0u && a.mrt.deferred) {
        colour=colour+a.mrt.target1.rgb*sqrt(a.material.diffuse);
    }
    if (!qcm_skin_lighting_finite3(colour)) {discard;}
    return colour;
}
