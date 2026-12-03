// Profile4 copy of surface_rare1a_dry_lit.wgsl body (kept identical; profile3 has no accumulation entry).
// Profile3: actual original dry Lit chain, Target0 RGB preview projection only.
// Original transparent S/R/H attachments/resolve are a separate consumer contract.
// Old canonical/profile0/1/2 stays in surface_rare1a_rgb_response.wgsl, with no g3 references.
qcm_Rare1aEGate rare1a_runtime_gate() {
    uint policy = select(params.rare1a_preview_policy==1u, 1u, 0u);
    return qcm_Rare1aEGate_make(policy,policy,1u);
}
qcm_Rare1aEGate rare1a_asset_gate(bool resident) {
    uint ready = select(resident, 1u, 0u);return qcm_Rare1aEGate_make(ready,ready,2u);
}
qcm_Rare1aEGate rare1a_lit_policy(uint policy) {
    uint selected = select(policy==1u, 1u, 0u);return qcm_Rare1aEGate_make(selected,selected,1u);
}
bool rare1a_lit_raw_rgb(float3 v) {
    return qcm_rare1a_e_finite3(v)&&all(v>=((float3)(0.0)))&&all(v<=((float3)(1.0)));
}
bool rare1a_lit_interval_inputs() {
    return all(params.rare1a_interval_lower_bytes<=((uint4)(255u)))&&all(params.rare1a_interval_upper_bytes<=((uint4)(255u)));
}
bool rare1a_lit_attenuation_inputs() {
    return rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_000)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_100)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_010)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_110)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_001)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_101)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_011)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_attenuation_111);
}
bool rare1a_lit_additive_inputs() {
    return rare1a_lit_raw_rgb(params.rare1a_volume_additive_000)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_100)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_010)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_110)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_001)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_101)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_011)&&
        rare1a_lit_raw_rgb(params.rare1a_volume_additive_111);
}
bool rare1a_lit_extinction_inputs() {
    return rare1a_lit_raw_rgb(params.rare1a_extinction_000)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_100)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_010)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_110)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_001)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_101)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_011)&&
        rare1a_lit_raw_rgb(params.rare1a_extinction_111);
}
qcm_Rare1aEGate rare1a_lit_field_gate(uint4 info, bool interval, bool raw_domain) {
    bool shape = all(info.xyz>((uint3)(0u)))&&info.w==1u&&(!interval||info.z>=3u);
    bool selected = params.rare1a_lit_field_policy==1u&&shape&&raw_domain;
    uint valid = select(selected, 1u, 0u);return qcm_Rare1aEGate_make(valid,valid,1u);
}
SurfaceLitAttributes rare1a_dry_lit_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);a.material_valid=false;a.rare1a_reference_profile=true;a.rare1a_lit_profile=true;
    qcm_Rare1aEGate pg = rare1a_runtime_gate();qcm_Rare1aEGate rg = rare1a_asset_gate(engine_source_record_validated());
    uint layer[51] = {(uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0, (uint)0};
    layer[0u]=params.constant_registers[85].x;
    layer[1u]=params.constant_registers[85].y;
    layer[2u]=params.constant_registers[85].z;
    layer[3u]=params.constant_registers[85].w;
    layer[4u]=params.constant_registers[86].x;
    layer[5u]=params.constant_registers[86].y;
    layer[6u]=params.constant_registers[86].z;
    layer[7u]=params.constant_registers[86].w;
    layer[8u]=params.constant_registers[87].x;
    layer[9u]=params.constant_registers[87].y;
    layer[10u]=params.constant_registers[87].z;
    layer[11u]=params.constant_registers[87].w;
    layer[12u]=params.constant_registers[88].x;
    layer[13u]=params.constant_registers[88].y;
    layer[14u]=params.constant_registers[88].z;
    layer[15u]=params.constant_registers[88].w;
    layer[16u]=params.constant_registers[89].x;
    layer[17u]=params.constant_registers[89].y;
    layer[18u]=params.constant_registers[89].z;
    layer[19u]=params.constant_registers[89].w;
    layer[20u]=params.constant_registers[90].x;
    layer[21u]=params.constant_registers[90].y;
    layer[22u]=params.constant_registers[90].z;
    layer[23u]=params.constant_registers[90].w;
    layer[24u]=params.constant_registers[91].x;
    layer[25u]=params.constant_registers[91].y;
    layer[26u]=params.constant_registers[91].z;
    layer[27u]=params.constant_registers[91].w;
    layer[28u]=params.constant_registers[92].x;
    layer[29u]=params.constant_registers[92].y;
    layer[30u]=params.constant_registers[92].z;
    layer[31u]=params.constant_registers[92].w;
    layer[32u]=params.constant_registers[93].x;
    layer[33u]=params.constant_registers[93].y;
    layer[34u]=params.constant_registers[93].z;
    layer[35u]=params.constant_registers[93].w;
    layer[36u]=params.constant_registers[95].x;
    layer[37u]=params.constant_registers[95].y;
    layer[38u]=params.constant_registers[95].z;
    layer[39u]=params.constant_registers[95].w;
    // Tail11 storage words are unconsumed texture-address carrier bytes, never used as raw pointer values.
    qcm_Rare1aFRaw raw = qcm_Rare1aFRaw_make(params.constant_registers[8],params.constant_registers[36],params.constant_registers[77],layer,1u,rg);
    qcm_Rare1aFInstance inst = qcm_Rare1aFInstance_make(params.rare1a_packed225,params.rare1a_control211,params.rare1a_select208,params.rare1a_subindex197,
        params.rare1a_scope_flags,params.rare1a_scope_frame,params.rare1a_word189,params.rare1a_word190,pg);
    uint2 viewport = engine_viewport_extent();
    // This frame extent is uniform for the draw. An absent extent is rejected before division; never a fallback camera.
    if (any(viewport==((uint2)(0u)))) {return a;}
    precise float2 camera8 = ((float2)(1.0))/((float2)(viewport));
    qcm_Rare1aFScene scene = qcm_Rare1aFScene_make(params.rare1a_time,params.rare1a_scene30_x,params.rare1a_scene23_x,params.rare1a_scene39_z,
        params.rare1a_camera9_x,camera8,params.rare1a_camera5_x,params.rare1a_scene248_z,params.rare1a_scene24_x,params.rare1a_sh_red.x,
        params.rare1a_scene134,params.rare1a_scene135,params.rare1a_scene136,params.rare1a_selfvis_direction,pg,pg);
    qcm_Rare1aFMesh mesh = qcm_Rare1aFMesh_make(s.uv,s.color,s.fragment_position.xy,s.fragment_position.w,s.raw_world_normal,s.world_tangent,s.front_facing,pg,pg);
    qcm_Rare1aFAssetGates ag = qcm_Rare1aFAssetGates_make(rare1a_asset_gate(engine_rare1a_c_is_resident()),rare1a_asset_gate(engine_rare1a_n_is_resident()),
        rare1a_asset_gate(engine_rare1a_side_is_resident()),rare1a_asset_gate(engine_rare1a_tx_is_resident()),rare1a_asset_gate(engine_rare1a_gate_is_resident()),
        rare1a_asset_gate(engine_rare1a_mask_is_resident()),rare1a_asset_gate(engine_rare1a_r5_is_resident()),rare1a_asset_gate(engine_rare1a_noise_is_resident()));
    // The real first-chain implicit samples, in own source order, occur before any entry varying return.
    qcm_Rare1aFChain first = qcm_rare1a_first_chain(raw,inst,scene,mesh,ag,pg,engine_rare1a_noise_view_info(),rare1a_c_sampler,rare1a_side_sampler,
        rare1a_noise_texture,rare1a_gate_texture,rare1a_mask_texture,rare1a_c_texture,rare1a_n_texture,rare1a_side_texture,rare1a_tx_texture,rare1a_r5_texture);
    // Preserve the existing preview prepass opacity policy; this extra sample is not claimed to be own colour-PS coverage.
    precise float old_opacity = sample_l0_opacity_mask(s.uv*params.l0_uv.xy+params.l0_uv.zw).r;
    qcm_Rare1aPDryPlan plan = qcm_rare1a_p_dry_plan(params.rare1a_frame_word,inst.word190,first.class_state,pg,pg);
    qcm_Rare1aPDryGeometry geometry = qcm_rare1a_p_dry_geometry(params.rare1a_camera6,first.geometry.position323,pg,pg);
    precise float3 object_x = float3(ddx_coarse(geometry.position4273.x), ddx_coarse(geometry.position4273.y), ddx_coarse(geometry.position4273.z));
    precise float3 object_y = float3(ddy_coarse(geometry.position4273.x), ddy_coarse(geometry.position4273.y), ddy_coarse(geometry.position4273.z));
    precise float2 uv_y = float2(ddy_coarse(s.uv.x), ddy_coarse(s.uv.y));
    precise float2 uv_x = float2(ddx_coarse(s.uv.x), ddx_coarse(s.uv.y));
    qcm_Rare1aPDryFinal dry = qcm_rare1a_p_dry_finish(first.response,plan,geometry,s.mesh_normal,s.model_position,object_x,object_y,uv_y,uv_x,pg,pg);
    // Fine UV calls are still mandatory before the selected SELFVIS trace branch.
    precise float2 fine_x = float2(ddx_fine(s.uv.x), ddx_fine(s.uv.y));
    precise float2 fine_y = float2(ddy_fine(s.uv.x), ddy_fine(s.uv.y));
    qcm_Rare1aVPrelude visibility = qcm_rare1a_v_prelude(first.geometry.position323,dry.other5404,fine_x,fine_y,params.rare1a_camera9_z,
        params.rare1a_scene726_xy,params.rare1a_scene724_x,pg);
    qcm_Rare1aRSmoothness material_smoothness = qcm_rare1a_r_smoothness(dry.g5974,pg);
    qcm_Rare1aRNormal rnormal = qcm_rare1a_r_from_front(first.geometry,params.rare1a_camera9_z,pg);
    precise float3 normal_x = float3(ddx_coarse(rnormal.value.x), ddx_coarse(rnormal.value.y), ddx_coarse(rnormal.value.z));
    qcm_Rare1aRX abs_x = qcm_rare1a_r_x(normal_x,pg);
    precise float3 normal_y = float3(ddy_coarse(rnormal.value.x), ddy_coarse(rnormal.value.y), ddy_coarse(rnormal.value.z));
    qcm_Rare1aRoughness roughness = qcm_rare1a_r_finish(rnormal,abs_x,normal_y,material_smoothness,pg);
    qcm_Rare1aSHPlan sh_plan = qcm_rare1a_sh_plan(params.rare1a_selfvis95,params.rare1a_selfvis96,first.geometry.selfvis_direction287,rnormal,first.geometry.position323,pg);
    precise float clip_y = ddy_coarse(s.fragment_position.w);precise float clip_x = ddx_coarse(s.fragment_position.w);
    qcm_Rare1aSH sh = qcm_rare1a_sh_finish(sh_plan,dry,rnormal,first.geometry,visibility,params.rare1a_sh_red,params.rare1a_sh_green,params.rare1a_sh_blue,
        params.rare1a_scene30_x,params.rare1a_scene30_w,params.rare1a_scene724_x,params.rare1a_scene724_w,clip_y,clip_x,s.fragment_position.z,pg);
    // Original own t31 RG -> conditional t32 RGB, both s3/LOD0; actual asset gates are independent.
    qcm_Rare1aEPlan energy_plan = qcm_rare1a_e_plan(sh.nv,roughness.value6707,dry.film5976,sh.f0_selected,pg,raw.r8.z,rg);
    qcm_Rare1aEnergy energy = qcm_rare1a_e_sample(energy_plan,rare1a_energy_texture,rare1a_film_texture,engine_preparation_source_s3,
        rare1a_asset_gate(engine_rare1a_energy_is_resident()),rare1a_asset_gate(engine_rare1a_film_is_resident()),rare1a_lit_policy(params.rare1a_lit_s3_policy));
    qcm_Rare1aSelect selected = qcm_rare1a_select_direct(sh,energy,roughness.value6707,dry.classification4184,params.rare1a_scene234_x,
        params.rare1a_scene235_w,params.rare1a_scene383_zw,params.rare1a_scene384,pg);
    qcm_Rare1aMUpstream upstream = (qcm_Rare1aMUpstream)0;upstream.relative323=first.geometry.position323;upstream.normal6668=rnormal.value;
    upstream.cd5971=dry.cd5971;upstream.additive4002=first.post.additive4002;upstream.material5403=dry.extra5403;
    upstream.material5978=dry.modifier5978;upstream.roughness_inverse6706=roughness.inverse6706;
    upstream.reflection7267=sh.reflection7267;upstream.selected9856=selected.value9856;upstream.sidecolour2830=first.first.color_side2830;
    upstream.amount_scale2839=first.first.amount_scale2839;upstream.amount5977=dry.amount5977;upstream.f0_selected=sh.f0_selected;
    upstream.cd5394=dry.mfp5394;upstream.diffuse7271=sh.diffuse7271;upstream.gate=pg;
    upstream.issues=first.issues|dry.issues|geometry.issues|visibility.issues|roughness.issues|sh.issues|selected.issues;
    if (first.computed!=1u||dry.computed!=1u||geometry.computed!=1u||visibility.computed!=1u||roughness.computed!=1u||sh.computed!=1u||selected.computed!=1u) {upstream.issues|=1u;}
    if (upstream.issues==0u) {upstream.computed=1u;}
    qcm_Rare1aMInstanceRaw instance_raw = qcm_Rare1aMInstanceRaw_make(params.rare1a_instance_values.x,params.rare1a_instance_values.y,params.rare1a_instance_values.z,
        params.rare1a_descriptor_index,params.rare1a_instance_colour32,params.rare1a_instance_colour48,pg);
    qcm_Rare1aMDescriptorRaw descriptor = qcm_Rare1aMDescriptorRaw_make(params.rare1a_descriptor_index,params.rare1a_descriptor_centre_radius,params.rare1a_descriptor_packed,pg);
    qcm_Rare1aMSceneRaw middle_scene = qcm_Rare1aMSceneRaw_make(params.rare1a_scene196,params.rare1a_scene8,params.rare1a_scene7,pg);
    qcm_Rare1aMInstance instance = qcm_rare1a_m_instance(instance_raw,descriptor,middle_scene,upstream);
    // Original instance first, only then the actual NV coarse pair; no helper is replayed.
    precise float nv_x = ddx_coarse(sh.nv.value);precise float nv_y = ddy_coarse(sh.nv.value);
    qcm_Rare1aViewFresnel view = qcm_rare1a_e_view_fresnel(sh.nv,nv_x,nv_y,instance.instance12,middle_scene.scene7.yz,pg,pg);
    qcm_Rare1aMResponse response = qcm_rare1a_m_response(instance,middle_scene,upstream,sh.nv,view);
    qcm_Rare1aAmount amount = qcm_rare1a_e_amount(view,energy,upstream.reflection7267,upstream.selected9856,upstream.sidecolour2830,
        upstream.amount_scale2839,upstream.amount5977,pg);
    qcm_Rare1aMBasis basis = qcm_rare1a_m_basis(response,amount,upstream);
    qcm_Rare1aBeer tx = (qcm_Rare1aBeer)0;tx.value=dry.tx5397;tx.computed=dry.computed;tx.issues=dry.issues;
    qcm_Rare1aCoverage coverage = (qcm_Rare1aCoverage)0;coverage.value=first.post.coverage4015;coverage.computed=first.post.computed;coverage.issues=first.post.issues;
    qcm_Rare1aMDistribution middle = qcm_rare1a_m_distribution(basis,response,amount,energy,upstream,sh.nv,tx,coverage,raw.r8,rg);
    a.rare1a_dry=dry;a.rare1a_energy=energy;a.rare1a_middle=middle;a.rare1a_roughness=roughness;
    // Same-invocation computed packets are private data, never parameter results.
    qcm_Rare1aLitComputed packets = qcm_Rare1aLitComputed_make(first,dry,plan,roughness,sh,sh_plan,visibility,middle);
    qcm_Rare1aEGate main_gate = rare1a_lit_policy(params.rare1a_lit_main_policy);
    qcm_Rare1aEGate late_gate = rare1a_lit_policy(params.rare1a_lit_late_policy);
    qcm_Rare1aEGate terminal_gate = rare1a_lit_policy(params.rare1a_lit_terminal_policy);
    qcm_Rare1aEGate geometry_gate = rare1a_lit_policy(params.rare1a_lit_geometry_policy);
    qcm_Rare1aEGate s3_gate = rare1a_lit_policy(params.rare1a_lit_s3_policy);
    qcm_Rare1aEGate s5_gate = rare1a_lit_policy(params.rare1a_lit_s5_policy);
    qcm_Rare1aMainScene main_scene = qcm_Rare1aMainScene_make(params.rare1a_lit_direction_shadow82,params.rare1a_lit_radiance83,
        params.rare1a_lit_alternate_cone84,params.rare1a_scene30_x,params.rare1a_lit_selector85_x,
        params.rare1a_lit_roughness85_z,params.rare1a_lit_flags392_z,params.rare1a_scene724_x,main_gate);
    qcm_Rare1aMainRecord main_record = qcm_Rare1aMainRecord_make(params.rare1a_lit_main_y,params.rare1a_lit_back_y,params.rare1a_lit_tx_y,
        rare1a_lit_policy(params.rare1a_lit_main_record_policy),rare1a_lit_policy(params.rare1a_lit_back_record_policy),
        rare1a_lit_policy(params.rare1a_lit_tx_record_policy));
    qcm_Rare1aLLocalScene local_scene = qcm_Rare1aLLocalScene_make(params.rare1a_lit_local_count71_x,params.rare1a_lit_local_skip_x,late_gate,
        rare1a_lit_policy(params.rare1a_lit_local_record_policy));
    qcm_Rare1aLLateScene late_scene = qcm_Rare1aLLateScene_make(params.rare1a_lit_exposure,params.rare1a_lit_scene24_yzw,params.rare1a_lit_scene23_yzw,
        params.rare1a_lit_scene60_w,params.rare1a_lit_scene693_x,params.rare1a_lit_scene55_x,camera8,
        params.rare1a_lit_scene56_xzw,params.rare1a_lit_scene44_z,params.rare1a_lit_scene472_xyz,
        params.rare1a_lit_scene660_xy,params.rare1a_lit_scene661_xy,params.rare1a_scene24_x,
        params.rare1a_lit_scene26_xyz,params.rare1a_lit_scene25_xyz,params.rare1a_lit_camera10_x,
        params.rare1a_lit_final_x,s.fragment_position.z,s.fragment_position.w,
        rare1a_lit_policy(params.rare1a_lit_exposure_policy),late_gate,geometry_gate,
        rare1a_lit_policy(params.rare1a_lit_final_record_policy));
    qcm_Rare1aLTerminalScene terminal_scene = qcm_Rare1aLTerminalScene_make(params.rare1a_lit_scene452_xyz,params.rare1a_lit_scene79_zw,params.rare1a_lit_scene451_x,
        params.rare1a_lit_scene451_w,params.rare1a_lit_terminal_z,terminal_gate,
        rare1a_lit_policy(params.rare1a_lit_terminal_record_policy));
    uint4 interval_info = engine_preparation_source_interval_view_info();
    uint4 attenuation_info = engine_preparation_source_volume_attenuation_view_info();
    uint4 additive_info = engine_preparation_source_volume_additive_view_info();
    uint4 extinction_info = engine_preparation_source_extinction_view_info();
    qcm_Rare1aEGate interval_gate = rare1a_lit_field_gate(interval_info,true,rare1a_lit_interval_inputs());
    qcm_Rare1aEGate attenuation_gate = rare1a_lit_field_gate(attenuation_info,false,rare1a_lit_attenuation_inputs());
    qcm_Rare1aEGate additive_gate = rare1a_lit_field_gate(additive_info,false,rare1a_lit_additive_inputs());
    qcm_Rare1aEGate extinction_gate = rare1a_lit_field_gate(extinction_info,false,rare1a_lit_extinction_inputs());
    qcm_Rare1aEGate missing_t96 = (qcm_Rare1aEGate)0;
    qcm_Rare1aLAssets assets = qcm_Rare1aLAssets_make(interval_gate,attenuation_gate,additive_gate,extinction_gate,missing_t96,
        1u,1u,1u,1u,0u,interval_info.z,s3_gate,s5_gate);
    // Actual original six-call chain once. All entry derivative/implicit sites precede this point.
    qcm_Rare1aLTerminal terminal = qcm_rare1a_lit_finite_chain_dry(packets,main_scene,main_record,local_scene,late_scene,terminal_scene,assets,
        rare1a_asset_gate(engine_rare1a_energy_is_resident()),rare1a_asset_gate(engine_rare1a_film_is_resident()),s3_gate,
        s.fragment_position.z,s.fragment_position.w,geometry_gate,rare1a_energy_texture,rare1a_film_texture,
        engine_preparation_source_interval,engine_preparation_source_volume_attenuation,engine_preparation_source_volume_additive,
        engine_preparation_source_extinction,engine_preparation_source_s3,engine_preparation_source_s5);
    a.rare1a_target0=terminal.target0;a.rare1a_target1=terminal.target1;
    // Every varying return occurs after all actual implicit samples and mandatory derivatives.
    uint failures = upstream.issues|instance.issues|view.issues|response.issues|amount.issues|basis.issues|middle.issues;
    if (failures!=0u||middle.computed!=1u||terminal.issues!=0u||terminal.computed!=1u||terminal.discard_required||any(viewport==((uint2)(0u)))||!s.mesh_normal_available||!qcm_rare1a_e_finite(old_opacity)) {return a;}
    if (params.rare1a_lit_projection_policy!=1u||params.ps582_normal_frame!=0u||params.ps582_e_enable!=0u||frame.light_count.y==0u) {return a;}
    a.albedo=dry.cd5971;a.normal=dry.normal5968;a.rare1a_cd=dry.cd5971;a.rare1a_f0=sh.f0_selected;
    a.rare1a_rgb_available=true;a.opacity=old_opacity;a.material_valid=true;return a;
}
SurfaceLitAttributes evaluate_material(Surface s) {return rare1a_dry_lit_material(s);}

// Profile4 (dry_original_mrt) MRT entry: Own Target0 -> S, Own Target1 -> R.
// No H writer in the isolated bit2-clear pass; resolve in surface_rare1a_original_resolve.hlsl.
struct Rare1aDryMrtOutput {
    float3 source_s : SV_Target0;
    float3 source_r : SV_Target1;
    uint coverage : SV_Coverage;
};

Rare1aDryMrtOutput fs_rare1a_dry_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface_at_sample(input, front_facing, sample_index);
    SurfaceLitAttributes a = evaluate_material(s);
    precise float opacity = engine_opacity(a);
    precise float opacity_dx = ddx(opacity);
    precise float opacity_dy = ddy(opacity);
    // All original upstream work and the ordinary opacity derivatives precede varying discard.
    Rare1aDryMrtOutput result_value = (Rare1aDryMrtOutput)0;
    result_value.coverage = 1u << sample_index;
    if (params.engine_alpha_cutoff >= 0.0) {
        result_value.coverage &= engine_coverage(opacity, opacity_dx, opacity_dy, params.engine_alpha_cutoff);
        if (result_value.coverage == 0u) { discard; }
    }
    if (!a.material_valid || sample_index >= 4u) { discard; }
    result_value.source_s = a.rare1a_target0.rgb;
    result_value.source_r = a.rare1a_target1;
    return result_value;
}