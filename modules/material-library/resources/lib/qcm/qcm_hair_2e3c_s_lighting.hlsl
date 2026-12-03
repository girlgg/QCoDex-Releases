// requires: qcm_hair_2e3c_diffuse, qcm_hair_2e3c_s_surface, qcm_hair_s_cached_numeric, qcm_hair_s_frame_producer
// SOURCE-ONLY own PS2e3c neutral/count1 lighting and ordinary terminal.
// PS text SHA256 477e0ca07f8ecdf8e7225329c5f614032ce9202f230dadb0ddfeea2c9f12aa18.
// No binding, texture call, derivative instruction, entry point, atomic or renderer API.
// Qualified original-semantic authored endpoints are not captured original runtime values.
// Every nonzero issues payload is UNCOMPUTED, never a valid black fallback.
// Whole S live acquisition, aux scheduling and backend bit conformity remain unverified.

struct qcm_Hair2e3cSRuntimeInputs {
    qcm_Hair2e3cScalarInput camera5_x;
    qcm_Hair2e3cScalarInput irradz_x; // %83 inputSig6.x, %219 <= -0
    qcm_Hair2e3cWordInput scene24_flags;
    qcm_Hair2e3cWordInput sky_t22_word;
    qcm_Hair2e3cWordInput sky_t23_converted_word; // ORIGINAL fptoui(255*load), not raw sample bits
    qcm_Hair2e3cQualification sky_word_source;
    qcm_Hair2e3cQualification original_runtime;
};
qcm_Hair2e3cSRuntimeInputs qcm_Hair2e3cSRuntimeInputs_make(qcm_Hair2e3cScalarInput camera5_x, qcm_Hair2e3cScalarInput irradz_x, qcm_Hair2e3cWordInput scene24_flags, qcm_Hair2e3cWordInput sky_t22_word, qcm_Hair2e3cWordInput sky_t23_converted_word, qcm_Hair2e3cQualification sky_word_source, qcm_Hair2e3cQualification original_runtime) { qcm_Hair2e3cSRuntimeInputs result_struct = {camera5_x, irradz_x, scene24_flags, sky_t22_word, sky_t23_converted_word, sky_word_source, original_runtime}; return result_struct; }struct qcm_Hair2e3cSRuntime { uint issues; uint value; };
qcm_Hair2e3cSRuntime qcm_Hair2e3cSRuntime_make(uint issues, uint value) { qcm_Hair2e3cSRuntime result_struct = {issues, value}; return result_struct; }struct qcm_Hair2e3cSLightingQualification { uint issues; uint numeric_profile; uint runtime_flags; };
qcm_Hair2e3cSLightingQualification qcm_Hair2e3cSLightingQualification_make(uint issues, uint numeric_profile, uint runtime_flags) { qcm_Hair2e3cSLightingQualification result_struct = {issues, numeric_profile, runtime_flags}; return result_struct; }struct qcm_Hair2e3cSMaterial { uint issues; float3 coat_color; float3 emission; float material_h; };
qcm_Hair2e3cSMaterial qcm_Hair2e3cSMaterial_make(uint issues, float3 coat_color, float3 emission, float material_h) { qcm_Hair2e3cSMaterial result_struct = {issues, coat_color, emission, material_h}; return result_struct; }struct qcm_Hair2e3cSProbeInputs {
    qcm_Hair2e3cScalarInput entity8;
    qcm_Hair2e3cVec4Input probe_position_radius;
    bool packed_position_provided; uint2 packed_position;
    qcm_Hair2e3cVec3Input scene196_xyz; qcm_Hair2e3cVec4Input scene8;
    qcm_Hair2e3cQualification original_selected_probe;
};
qcm_Hair2e3cSProbeInputs qcm_Hair2e3cSProbeInputs_make(qcm_Hair2e3cScalarInput entity8, qcm_Hair2e3cVec4Input probe_position_radius, bool packed_position_provided, uint2 packed_position, qcm_Hair2e3cVec3Input scene196_xyz, qcm_Hair2e3cVec4Input scene8, qcm_Hair2e3cQualification original_selected_probe) { qcm_Hair2e3cSProbeInputs result_struct = {entity8, probe_position_radius, packed_position_provided, packed_position, scene196_xyz, scene8, original_selected_probe}; return result_struct; }struct qcm_Hair2e3cSEnergy { uint issues; float3 energy; float phi; };
qcm_Hair2e3cSEnergy qcm_Hair2e3cSEnergy_make(uint issues, float3 energy, float phi) { qcm_Hair2e3cSEnergy result_struct = {issues, energy, phi}; return result_struct; }// Explicit result bridge: consumes the sibling frame producer, not a ready inference.
// The tuple is retained so y/z and entity12 cannot be silently replaced by scene7.x.
struct qcm_Hair2e3cSFrameResponseInput {
    bool provided;
    qcm_Hair2e3cWordInput numeric_profile;
    qcm_Hair2e3cScalarInput scene7_y; qcm_Hair2e3cScalarInput scene7_z;
    qcm_Hair2e3cScalarInput entity12;
    qcm_Hair2e3cScalarInput coarse_dx_nv; qcm_Hair2e3cScalarInput coarse_dy_nv;
    qcm_Hair2e3cScalarInput sat_nv;
    qcm_Hair2e3cQualification same_original_tuple;
    qcm_Hair2e3cQualification original_sample_quad;
    qcm_Hair2e3cQualification selected_numeric_producer;
};
qcm_Hair2e3cSFrameResponseInput qcm_Hair2e3cSFrameResponseInput_make(bool provided, qcm_Hair2e3cWordInput numeric_profile, qcm_Hair2e3cScalarInput scene7_y, qcm_Hair2e3cScalarInput scene7_z, qcm_Hair2e3cScalarInput entity12, qcm_Hair2e3cScalarInput coarse_dx_nv, qcm_Hair2e3cScalarInput coarse_dy_nv, qcm_Hair2e3cScalarInput sat_nv, qcm_Hair2e3cQualification same_original_tuple, qcm_Hair2e3cQualification original_sample_quad, qcm_Hair2e3cQualification selected_numeric_producer) { qcm_Hair2e3cSFrameResponseInput result_struct = {provided, numeric_profile, scene7_y, scene7_z, entity12, coarse_dx_nv, coarse_dy_nv, sat_nv, same_original_tuple, original_sample_quad, selected_numeric_producer}; return result_struct; }struct qcm_Hair2e3cSAmbientInputs {
    qcm_Hair2e3cVec4Input entity32; qcm_Hair2e3cScalarInput scene7_x;
    qcm_Hair2e3cVec3Input reflected_rgb; // exact %9331..33, AFTER acquisition/absAlpha blend
    qcm_Hair2e3cQualification reflected_source;
    qcm_Hair2e3cVec4Input t31; qcm_Hair2e3cQualification t31_sample;
};
qcm_Hair2e3cSAmbientInputs qcm_Hair2e3cSAmbientInputs_make(qcm_Hair2e3cVec4Input entity32, qcm_Hair2e3cScalarInput scene7_x, qcm_Hair2e3cVec3Input reflected_rgb, qcm_Hair2e3cQualification reflected_source, qcm_Hair2e3cVec4Input t31, qcm_Hair2e3cQualification t31_sample) { qcm_Hair2e3cSAmbientInputs result_struct = {entity32, scene7_x, reflected_rgb, reflected_source, t31, t31_sample}; return result_struct; }struct qcm_Hair2e3cSAmbient { uint issues; bool enabled; float3 value; float phi; };
qcm_Hair2e3cSAmbient qcm_Hair2e3cSAmbient_make(uint issues, bool enabled, float3 value, float phi) { qcm_Hair2e3cSAmbient result_struct = {issues, enabled, value, phi}; return result_struct; }struct qcm_Hair2e3cSMainInputs {
    qcm_Hair2e3cScalarInput scene84_z; qcm_Hair2e3cScalarInput scene84_w;
    qcm_Hair2e3cQualification own_lobe_producer;
    qcm_HairSCachedQualification own_cached_identity;
    qcm_HairSCachedWordInput own_cached_profile; // independently supplied leaf profile1; D profile2 maps explicitly
};
qcm_Hair2e3cSMainInputs qcm_Hair2e3cSMainInputs_make(qcm_Hair2e3cScalarInput scene84_z, qcm_Hair2e3cScalarInput scene84_w, qcm_Hair2e3cQualification own_lobe_producer, qcm_HairSCachedQualification own_cached_identity, qcm_HairSCachedWordInput own_cached_profile) { qcm_Hair2e3cSMainInputs result_struct = {scene84_z, scene84_w, own_lobe_producer, own_cached_identity, own_cached_profile}; return result_struct; }struct qcm_Hair2e3cSLobeGeometry { uint issues; float3 half_s; float cos_n_squared; float abs_nl; };
qcm_Hair2e3cSLobeGeometry qcm_Hair2e3cSLobeGeometry_make(uint issues, float3 half_s, float cos_n_squared, float abs_nl) { qcm_Hair2e3cSLobeGeometry result_struct = {issues, half_s, cos_n_squared, abs_nl}; return result_struct; }struct qcm_Hair2e3cSLobes { uint issues; float first; float second; float3 response; };
qcm_Hair2e3cSLobes qcm_Hair2e3cSLobes_make(uint issues, float first, float second, float3 response) { qcm_Hair2e3cSLobes result_struct = {issues, first, second, response}; return result_struct; }struct qcm_Hair2e3cSAuxInputs {
    qcm_Hair2e3cScalarInput fragment_position_w; // original %105 SV_Position.w, NOT z
    qcm_Hair2e3cScalarInput camera8_z; qcm_Hair2e3cScalarInput scene133_z;
    qcm_Hair2e3cVec2Input scene273_xy;
    qcm_Hair2e3cQualification same_sample_producer;
};
qcm_Hair2e3cSAuxInputs qcm_Hair2e3cSAuxInputs_make(qcm_Hair2e3cScalarInput fragment_position_w, qcm_Hair2e3cScalarInput camera8_z, qcm_Hair2e3cScalarInput scene133_z, qcm_Hair2e3cVec2Input scene273_xy, qcm_Hair2e3cQualification same_sample_producer) { qcm_Hair2e3cSAuxInputs result_struct = {fragment_position_w, camera8_z, scene133_z, scene273_xy, same_sample_producer}; return result_struct; }struct qcm_Hair2e3cSAux { uint issues; float3 scaled_mfp; bool enabled; float3 half_mfp; float3 sqrt_cd; };
qcm_Hair2e3cSAux qcm_Hair2e3cSAux_make(uint issues, float3 scaled_mfp, bool enabled, float3 half_mfp, float3 sqrt_cd) { qcm_Hair2e3cSAux result_struct = {issues, scaled_mfp, enabled, half_mfp, sqrt_cd}; return result_struct; }struct qcm_Hair2e3cSTerminal { uint issues; float4 target0; float4 target1; bool aux_enabled; };
qcm_Hair2e3cSTerminal qcm_Hair2e3cSTerminal_make(uint issues, float4 target0, float4 target1, bool aux_enabled) { qcm_Hair2e3cSTerminal result_struct = {issues, target0, target1, aux_enabled}; return result_struct; }// F910..941/%627 F972 and F4634..4664. Neutral scene24 &3==0 makes %600=false.
// Original optional t81 classification is not implemented or inferred here.
qcm_Hair2e3cSRuntime qcm_hair_2e3c_s_runtime(qcm_Hair2e3cSRuntimeInputs p) {
    uint issues = qcm_hair_2e3c_scalar_issues(p.camera5_x)|qcm_hair_2e3c_scalar_issues(p.irradz_x)|qcm_hair_2e3c_qualification_issues(p.original_runtime);
    if (issues != 0u) { return qcm_Hair2e3cSRuntime_make(issues,0u); }
    if (!p.scene24_flags.provided || !p.sky_t22_word.provided) { return qcm_Hair2e3cSRuntime_make(qcm_hair_2e3c_issue_missing,0u); }
    if ((p.scene24_flags.value&19u) != 0u) { return qcm_Hair2e3cSRuntime_make(qcm_hair_2e3c_issue_unsupported,0u); }
    uint camera = select(p.camera5_x.value != 0.0, 64u, 0u);
    uint varying_selected = select(p.irradz_x.value <= -0.0, camera|256u, camera);
    uint base_flags = 0u|varying_selected; // %601=0 under the explicitly checked original inactive branch
    uint flags = base_flags;
    if ((p.sky_t22_word.value&229376u) != 0u) {
        uint sky_issues = qcm_hair_2e3c_qualification_issues(p.sky_word_source);
        if (sky_issues != 0u) { return qcm_Hair2e3cSRuntime_make(sky_issues,0u); }
        if (!p.sky_t23_converted_word.provided) { return qcm_Hair2e3cSRuntime_make(qcm_hair_2e3c_issue_missing,0u); }
        uint packed = p.sky_t23_converted_word.value;
        uint low3 = packed&7u;
        uint sky_bits = low3<<2u;
        uint special = select((packed&5u)==1u || low3==5u, 2u, 0u);
        flags = (sky_bits|base_flags)|special;
    }
    // The complete original def-use can only OR {0/1,64,256,(low3<<2),0/2}.
    // Thus bit128 is absent; never borrow raw R8.x bit128 for this runtime value.
    return qcm_Hair2e3cSRuntime_make(0u,flags);
}
qcm_Hair2e3cSLightingQualification qcm_hair_2e3c_s_lighting_qualification(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSQualification q, qcm_Hair2e3cSRuntime runtime, qcm_Hair2e3cQualification same_neutral_path) {
    uint issues = base.issues|q.issues|runtime.issues|qcm_hair_2e3c_qualification_issues(same_neutral_path);
    if (issues != 0u) { return qcm_Hair2e3cSLightingQualification_make(issues,0u,0u); }
    if (any(base.raw_r8 != q.raw_r8) || any(base.raw_r86 != q.raw_r86)) { return qcm_Hair2e3cSLightingQualification_make(qcm_hair_2e3c_issue_profile,0u,0u); }
    if ((runtime.value&63u) != 0u || (runtime.value&128u) != 0u) { return qcm_Hair2e3cSLightingQualification_make(qcm_hair_2e3c_issue_unsupported,0u,0u); }
    return qcm_Hair2e3cSLightingQualification_make(0u,base.numeric_profile,runtime.value);
}
uint qcm_hair_2e3c_s_neutral_issues(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cLocalSurface surface) {
    uint issues = q.issues|surface.issues;
    if (issues != 0u) { return issues; }
    if (surface.numeric_profile != q.numeric_profile) { return qcm_hair_2e3c_issue_profile; }
    if (!qcm_hair_2e3c_finite3(surface.cd) || !qcm_hair_2e3c_finite3(surface.f0) || !qcm_hair_2e3c_finite3(surface.normal) || !qcm_hair_2e3c_finite(surface.local_g) || !qcm_hair_2e3c_finite(surface.prepared_g) || !qcm_hair_2e3c_finite(surface.occlusion)) { return qcm_hair_2e3c_issue_nonfinite; }
    if (any(surface.cd<((float3)(0.0))) || any(surface.cd>((float3)(1.0))) || any(surface.f0<((float3)(0.0))) || any(surface.f0>((float3)(1.0)))) { return qcm_hair_2e3c_issue_range; }
    if (surface.film!=0.0 || surface.coat_exponent!=0.0 || surface.coat_amount!=0.0 || surface.extra!=0.0 || surface.mark!=0.0 || surface.coverage!=1.0) {
        return qcm_hair_2e3c_issue_unsupported;
    }
    return 0u;
}
// F2160..2177 + F2495..2518 + F2674..2699 + selected count1 phis F3139..3180.
// D local surface loses local RGB before instance tint and R87.x. Preserve both independently.
qcm_Hair2e3cSMaterial qcm_hair_2e3c_s_material(qcm_Hair2e3cSLightingQualification lq, qcm_Hair2e3cSQualification q, qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cWordsInput raw_r87, qcm_Hair2e3cLocalInputs local) {
    uint issues = lq.issues|q.issues|base.issues|qcm_hair_2e3c_vec4_issues(local.t71)|qcm_hair_2e3c_qualification_issues(local.t71_native_sample);
    if (issues != 0u) { return qcm_Hair2e3cSMaterial_make(issues,((float3)(0.0)),((float3)(0.0)),0.0); }
    if (!raw_r87.provided) { return qcm_Hair2e3cSMaterial_make(qcm_hair_2e3c_issue_missing,((float3)(0.0)),((float3)(0.0)),0.0); }
    if (any(base.raw_r8!=q.raw_r8) || any(base.raw_r86!=q.raw_r86)) {
        return qcm_Hair2e3cSMaterial_make(qcm_hair_2e3c_issue_profile,((float3)(0.0)),((float3)(0.0)),0.0);
    }
    if (any(local.t71.value<((float4)(0.0))) || any(local.t71.value>((float4)(1.0)))) { return qcm_Hair2e3cSMaterial_make(qcm_hair_2e3c_issue_range,((float3)(0.0)),((float3)(0.0)),0.0); }
    uint tintword = base.raw_r88.x;
    precise float3 tint = float3(float(tintword&255u), float((tintword>>8u)&255u), float((tintword>>16u)&255u))*asfloat(0x3b808081u);
    precise float3 tint2 = tint*tint; precise float3 delta = tint2+((float3)(-1.0));
    precise float3 tint_mix = 1.0*delta+((float3)(1.0)); // flags12clear original mask1
    precise float3 color = tint_mix*local.t71.value.xyz; // %1927..29 BEFORE later instance tint
    precise float luma = dot(color,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 normalized = ((float3)(1.0)); // original low-luma phi, not missing color default
    if (luma>asfloat(0x33ff8cf1u)) { precise float inv = 1.0/luma; normalized=qcm_hair_2e3c_sat3(inv*color); }
    uint packed = q.raw_r93.y;
    uint r_bits = (packed<<4u)&32752u; uint g_bits = (packed>>7u)&32752u; uint b_bits = (packed>>22u)<<5u;
    precise float3 reference = float3(float2(f16tof32((r_bits) & 65535u), f16tof32((r_bits) >> 16u)).x, float2(f16tof32((g_bits) & 65535u), f16tof32((g_bits) >> 16u)).x, float2(f16tof32((b_bits) & 65535u), f16tof32((b_bits) >> 16u)).x);
    precise float lerp = float(raw_r87.value.x>>24u)*asfloat(0x3b808081u);
    precise float3 difference = normalized-reference; precise float3 product = difference*lerp; precise float3 coat_color = product+reference;
    if (!qcm_hair_2e3c_finite3(color) || !qcm_hair_2e3c_finite(luma) || !qcm_hair_2e3c_finite3(coat_color)) { return qcm_Hair2e3cSMaterial_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),((float3)(0.0)),0.0); }
    // Exact selected raw R85.x bit9clear emission branch and bit17clear h/coat branch.
    // This does not support active_issues emissive/weather/overlay paths; qualification rejects those.
    return qcm_Hair2e3cSMaterial_make(0u,coat_color,((float3)(0.0)),0.0);
}
// F10889..10955. Same own selected-probe geometry as D, with entity8 instead of16.
// Never divide D gain by entity16, which may legitimately be zero.
qcm_Hair2e3cScalar qcm_hair_2e3c_s_probe_gain(qcm_Hair2e3cFrame frame, qcm_Hair2e3cVec3Input position, qcm_Hair2e3cSProbeInputs p) {
    uint issues = frame.issues|qcm_hair_2e3c_vec3_issues(position)|qcm_hair_2e3c_scalar_issues(p.entity8)|qcm_hair_2e3c_vec4_issues(p.probe_position_radius)|qcm_hair_2e3c_vec3_issues(p.scene196_xyz)|qcm_hair_2e3c_vec4_issues(p.scene8)|qcm_hair_2e3c_qualification_issues(p.original_selected_probe);
    if (issues!=0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (!p.packed_position_provided) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_missing,0.0); }
    precise float radius = p.probe_position_radius.value.w;
    if (radius<=0.0 || p.entity8.value<0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_range,0.0); }
    uint px = p.packed_position.x&2097151u; uint py_low = p.packed_position.x>>21u;
    uint py_hi = (p.packed_position.y<<11u)&2095104u; uint py = py_hi|py_low; uint pz = (p.packed_position.y>>10u)&2097151u;
    precise float3 fraction = float3(float(px), float(py), float(pz))/2097151.0;
    precise float3 fraction2 = fraction*2.0; precise float3 decoded = fraction2+((float3)(-1.0));
    precise float3 local = radius*decoded; precise float3 world = p.probe_position_radius.value.xyz+local;
    precise float3 relative = world-p.scene196_xyz.value; precise float3 delta = relative-position.value;
    precise float x2 = delta.x*delta.x; precise float y2 = delta.y*delta.y; precise float xy2 = y2+x2; precise float z2 = delta.z*delta.z; precise float d2 = xy2+z2;
    precise float twice_radius = radius*2.0;
    if (!qcm_hair_2e3c_finite3(world) || !qcm_hair_2e3c_finite3(delta) || !qcm_hair_2e3c_finite(d2) || !qcm_hair_2e3c_finite(twice_radius) || twice_radius==0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float distance = sqrt(d2); precise float ratio = distance/twice_radius; precise float falloff = qcm_hair_2e3c_sat(1.0-ratio);
    precise float gain_mul = p.scene8.value.x*falloff; precise float gain_pre = gain_mul+p.scene8.value.y;
    precise float vertical = dot(float3(0.0, 0.0, 1.0),frame.ng); precise float vertical_mul = vertical*p.scene8.value.z; precise float vertical_pre = vertical_mul+p.scene8.value.w;
    if (!qcm_hair_2e3c_finite(gain_pre) || !qcm_hair_2e3c_finite(vertical_pre)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float factor = qcm_hair_2e3c_sat(vertical_pre)*qcm_hair_2e3c_sat(gain_pre); precise float value = factor*p.entity8.value;
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}
// F8120..8128/F8161..8165. Phi is reciprocal(B+A)-1, NEVER scene7.x.
qcm_Hair2e3cSEnergy qcm_hair_2e3c_s_energy(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec4Input p, qcm_Hair2e3cQualification source) {
    uint issues = surface.issues|qcm_hair_2e3c_vec4_issues(p)|qcm_hair_2e3c_qualification_issues(source);
    if (issues!=0u) { return qcm_Hair2e3cSEnergy_make(issues,((float3)(0.0)),0.0); }
    if (surface.film!=0.0) { return qcm_Hair2e3cSEnergy_make(qcm_hair_2e3c_issue_unsupported,((float3)(0.0)),0.0); }
    precise float3 product = p.value.z*surface.f0; precise float3 energy = product+((float3)(p.value.w));
    precise float sum = p.value.z+p.value.w;
    if (!qcm_hair_2e3c_finite(sum) || sum==0.0 || !qcm_hair_2e3c_finite3(product) || !qcm_hair_2e3c_finite3(energy)) { return qcm_Hair2e3cSEnergy_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),0.0); }
    precise float reciprocal = 1.0/sum; precise float phi = reciprocal + -1.0;
    if (!qcm_hair_2e3c_finite(phi)) { return qcm_Hair2e3cSEnergy_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),0.0); }
    return qcm_Hair2e3cSEnergy_make(0u,energy,phi);
}

// F10984..11009 result-only bridge. The sibling owns the source/cached producer.
// No scalar0 or h0 is inferred from material h0, missing derivatives, or ready defaults.
qcm_Hair2e3cScalar qcm_hair_2e3c_s_frame_response(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cView view, qcm_Hair2e3cSFrameResponseInput p, qcm_HairSFrameProducerResult producer) {
    uint issues = q.issues|view.issues|qcm_hair_2e3c_scalar_issues(p.scene7_y)|qcm_hair_2e3c_scalar_issues(p.scene7_z)|qcm_hair_2e3c_scalar_issues(p.entity12)|qcm_hair_2e3c_scalar_issues(p.coarse_dx_nv)|qcm_hair_2e3c_scalar_issues(p.coarse_dy_nv)|qcm_hair_2e3c_scalar_issues(p.sat_nv)|qcm_hair_2e3c_qualification_issues(p.same_original_tuple)|qcm_hair_2e3c_qualification_issues(p.original_sample_quad)|qcm_hair_2e3c_qualification_issues(p.selected_numeric_producer);
    if (issues!=0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (!p.provided || !p.numeric_profile.provided) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_missing,0.0); }
    if (producer.issues!=0u || !producer.branch_enabled || !producer.computed) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0); }
    if (p.numeric_profile.value!=q.numeric_profile || producer.prefix_profile!=qcm_hair_s_frame_prefix_source_ordered ||
        asuint(p.sat_nv.value)!=asuint(view.nv) || producer.source.sat_nv_word!=asuint(p.sat_nv.value) ||
        producer.source.coarse_dx_word!=asuint(p.coarse_dx_nv.value) || producer.source.coarse_dy_word!=asuint(p.coarse_dy_nv.value) ||
        producer.source.entity12_word!=asuint(p.entity12.value) || producer.source.scene7_y_word!=asuint(p.scene7_y.value) || producer.source.scene7_z_word!=asuint(p.scene7_z.value)) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0);
    }
    // Explicit bridge between local selector enums: p.numeric_profile is authored and
    // must equal this selected D preview mode. Neither enum is a renderer default.
    qcm_HairSFrameWordInput selector = qcm_HairSFrameWordInput_make(p.numeric_profile.provided,p.numeric_profile.value);
    qcm_HairSFrameFactorResult factor = qcm_hair_s_frame_factor_from_source_producer(producer,selector);
    if (factor.issues!=0u || factor.dependency_issues!=0u || !factor.branch_enabled || !factor.computed || factor.prefix_profile!=qcm_hair_s_frame_prefix_source_ordered || factor.conversion_profile!=p.numeric_profile.value) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0);
    }
    precise float value = asfloat(factor.factor_word);
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_nonfinite,0.0); }
    if (value<0.0 || value>1.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_range,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}
// F10957..10983. Cd reference differs from LOCAL coat color (pre-instance RGB).
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_frame_color(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec4Input entity32) {
    uint issues = surface.issues|qcm_hair_2e3c_vec4_issues(entity32);
    if (issues!=0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    precise float luma = dot(surface.cd,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_hair_2e3c_finite(luma)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float3 reference = ((float3)(1.0)); // ORIGINAL low-luma phi
    if (luma>asfloat(0x33ff8cf1u)) { precise float inv = 1.0/luma; reference=qcm_hair_2e3c_sat3(inv*surface.cd); }
    precise float3 difference = entity32.value.xyz-reference;
    precise float3 product = difference*entity32.value.w; precise float3 value = product+reference;
    if (!qcm_hair_2e3c_finite3(product) || !qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}
// F8101..8108 + F11010..11029 + F11103..11127 + F11145..11168.
// Ambient enabled when raw R8.z bit20 CLEAR. S gain/entity32, D gain/entity48,
// scene7.x, scene7.y/z, material_h and energy phi remain distinct endpoints.
qcm_Hair2e3cSAmbient qcm_hair_2e3c_s_ambient(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSIrradiancePair irradiance, qcm_Hair2e3cScalar probe_s, qcm_Hair2e3cScalar frame_response, qcm_Hair2e3cSAmbientInputs p) {
    uint prerequisite = qcm_hair_2e3c_s_neutral_issues(q,surface)|material_q.issues|view.issues|material.issues;
    if (prerequisite!=0u) { return qcm_Hair2e3cSAmbient_make(prerequisite,false,((float3)(0.0)),0.0); }
    if (material.material_h!=0.0) { return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_unsupported,false,((float3)(0.0)),0.0); }
    if ((material_q.raw_r8.z&1048576u)!=0u) {
        precise float3 value = surface.coverage*material.emission;
        if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_numeric_domain,false,((float3)(0.0)),0.0); }
        return qcm_Hair2e3cSAmbient_make(0u,false,value,0.0); // original %6872..74/%9634 inactive phi0
    }
    uint active_issues = irradiance.issues|probe_s.issues|frame_response.issues|qcm_hair_2e3c_scalar_issues(p.scene7_x)|qcm_hair_2e3c_vec3_issues(p.reflected_rgb)|qcm_hair_2e3c_qualification_issues(p.reflected_source);
    if (active_issues!=0u) { return qcm_Hair2e3cSAmbient_make(active_issues,false,((float3)(0.0)),0.0); }
    if (!qcm_hair_2e3c_finite3(irradiance.forward) || !qcm_hair_2e3c_finite3(irradiance.backward) || !qcm_hair_2e3c_finite(probe_s.value) || !qcm_hair_2e3c_finite(frame_response.value)) {
        return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_nonfinite,false,((float3)(0.0)),0.0);
    }
    qcm_Hair2e3cVec3 color = qcm_hair_2e3c_s_frame_color(surface,p.entity32);
    qcm_Hair2e3cSEnergy energy = qcm_hair_2e3c_s_energy(surface,p.t31,p.t31_sample);
    qcm_Hair2e3cScalar coat = qcm_hair_2e3c_coat(surface,view.nv); // evaluated even though original coat amount0
    uint kernel = color.issues|energy.issues|coat.issues;
    if (kernel!=0u) { return qcm_Hair2e3cSAmbient_make(kernel,false,((float3)(0.0)),0.0); }
    precise float3 front_inverse = ((float3)(1.0))-irradiance.forward;
    precise float3 front_mix = p.scene7_x.value*front_inverse; precise float3 front_blend = front_mix+irradiance.forward;
    precise float frame_gain = probe_s.value*frame_response.value;
    precise float3 frame_color = frame_gain*color.value; precise float3 frame_lit = frame_color*front_blend;
    precise float3 frame_emission = frame_lit+material.emission;
    // Retain h interpolation and coat products even in qualified original h0/amount0.
    precise float3 reflection_difference = irradiance.forward-p.reflected_rgb.value;
    precise float3 reflection_mix = reflection_difference*material.material_h;
    precise float3 coat_reflection_input = reflection_mix+p.reflected_rgb.value;
    precise float3 coat_color_product = coat_reflection_input*material.coat_color;
    precise float3 coat_reflection = coat_color_product*coat.value;
    precise float one_minus_coat = 1.0-coat.value;
    precise float3 reflected_energy = p.reflected_rgb.value*energy.energy;
    precise float3 reflected_base = reflected_energy*one_minus_coat;
    precise float3 reflected_with_coat = reflected_base+coat_reflection;
    precise float3 phi_f0 = energy.phi*surface.f0; precise float3 compensation = phi_f0+((float3)(1.0));
    precise float3 compensated = reflected_with_coat*compensation;
    precise float3 incoming = frame_emission+compensated; precise float3 value = incoming*surface.coverage;
    if (!qcm_hair_2e3c_finite3(frame_color) || !qcm_hair_2e3c_finite3(frame_lit) || !qcm_hair_2e3c_finite3(frame_emission) || !qcm_hair_2e3c_finite3(coat_color_product) || !qcm_hair_2e3c_finite3(reflected_energy) || !qcm_hair_2e3c_finite3(compensation) || !qcm_hair_2e3c_finite3(compensated) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_numeric_domain,false,((float3)(0.0)),0.0);
    }
    return qcm_Hair2e3cSAmbient_make(0u,true,value,energy.phi);
}

// F7755..7762 + F11366..11422. This uses the BASE mirror view %6549..51,
// not the anisotropically bent backward irradiance direction %6589..91.
qcm_Hair2e3cSLobeGeometry qcm_hair_2e3c_s_lobe_geometry(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry main, float3 direction, float control_w, float cone_w) {
    uint issues = surface.issues|view.issues|main.issues;
    if (issues!=0u) { return qcm_Hair2e3cSLobeGeometry_make(issues,((float3)(0.0)),0.0,0.0); }
    precise float normal_dot = dot(view.away,surface.normal); precise float twice = normal_dot*2.0;
    precise float3 projection = twice*surface.normal; precise float3 mirror = view.away-projection;
    precise float directional_dot = dot(direction,mirror);
    if (!qcm_hair_2e3c_finite(directional_dot)) { return qcm_Hair2e3cSLobeGeometry_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),0.0,0.0); }
    precise float3 selected = mirror;
    if (!(directional_dot>cone_w)) {
        precise float3 base = cone_w*direction;
        precise float x0 = direction.z*mirror.y; precise float x1 = direction.y*mirror.z; precise float cx = x0-x1;
        precise float y0 = direction.x*mirror.z; precise float y1 = direction.z*mirror.x; precise float cy = y0-y1;
        precise float z0 = direction.y*mirror.x; precise float z1 = direction.x*mirror.y; precise float cz = z0-z1;
        precise float sx0 = cz*direction.y; precise float sx1 = cy*direction.z; precise float sx = sx0-sx1;
        precise float sy0 = cx*direction.z; precise float sy1 = cz*direction.x; precise float sy = sy0-sy1;
        precise float sz0 = cy*direction.x; precise float sz1 = cx*direction.y; precise float sz = sz0-sz1;
        precise float3 second = float3(sx, sy, sz); precise float l2 = dot(second,second);
        if (!qcm_hair_2e3c_finite(l2) || l2<=0.0) { return qcm_Hair2e3cSLobeGeometry_make(qcm_hair_2e3c_issue_normalization,((float3)(0.0)),0.0,0.0); }
        precise float reciprocal = rsqrt(l2); precise float gain = reciprocal*abs(control_w);
        precise float3 offset = gain*second; selected=offset+base;
    }
    // Original normal normalization and corrected half-vector normalization both execute.
    qcm_Hair2e3cVec3 normal = qcm_hair_2e3c_normalize(surface.normal);
    precise float3 half_source = selected-view.away; qcm_Hair2e3cVec3 half_s = qcm_hair_2e3c_normalize(half_source);
    uint normalized_issues = normal.issues|half_s.issues;
    if (normalized_issues!=0u) { return qcm_Hair2e3cSLobeGeometry_make(normalized_issues,((float3)(0.0)),0.0,0.0); }
    precise float cosine = dot(normal.value,half_s.value); precise float cosine2 = cosine*cosine; precise float abs_nl = abs(main.nl);
    if (!qcm_hair_2e3c_finite(cosine2) || !qcm_hair_2e3c_finite(abs_nl)) { return qcm_Hair2e3cSLobeGeometry_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),0.0,0.0); }
    return qcm_Hair2e3cSLobeGeometry_make(0u,half_s.value,cosine2,abs_nl);
}
// F11463..11468/F11514..11519. No SAT. Profile1 is explicit source-domain arithmetic;
// profile2 calls only the pinned own SM120 cached static leaf, with its own profile ID1.
qcm_Hair2e3cScalar qcm_hair_2e3c_s_power07489(float r4, uint numeric_profile, qcm_Hair2e3cSMainInputs p) {
    uint qualified = qcm_hair_2e3c_qualification_issues(p.own_lobe_producer);
    if (qualified!=0u) { return qcm_Hair2e3cScalar_make(qualified,0.0); }
    if (!qcm_hair_2e3c_finite(r4) || r4<=0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    if (numeric_profile==1u) {
        precise float integer_as_float = float(asint(r4));
        precise float product = integer_as_float*asfloat(0x3f3fb98cu);
        precise float operand = product+asfloat(0x4d7f13e2u);
        if (!qcm_hair_2e3c_finite(operand) || operand< -2147483648.0 || operand>=2147483648.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_integer_domain,0.0); }
        int converted = int(operand); precise float value = asfloat(converted);
        if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
        return qcm_Hair2e3cScalar_make(0u,value);
    }
    if (numeric_profile!=2u) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0); }
    qcm_HairSCachedMainLobeInputs input = qcm_HairSCachedMainLobeInputs_make(p.own_cached_identity,p.own_cached_profile,
        qcm_HairSCachedWordInput_make(true,asuint(r4)),
        qcm_HairSCachedQualification_make(p.own_lobe_producer.provided,p.own_lobe_producer.qualified));
    qcm_HairSCachedWordResult result = qcm_hair_s_cached_main_lobe_word(input);
    // Cached leaf has a different issue namespace. Do not OR it into D codes.
    if (result.issues!=0u || !result.computed) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_qualification|qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float value = asfloat(result.value_word);
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}
// F11423..11478/F11479..11528. Retain ordered polynomial and bit sqrt recipes.
// The B lobe uses r4*a, while A uses a*r4. No generic BRDF/pow or SAT substitute.
qcm_Hair2e3cScalar qcm_hair_2e3c_s_lobe(float smoothness, float3 axis, float anisotropy, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cView view, float scene84_z, bool first, uint numeric_profile, qcm_Hair2e3cSMainInputs p) {
    uint issues = geometry.issues|view.issues;
    if (issues!=0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    precise float rough0 = 1.0-smoothness; precise float rough = max(rough0,asfloat(0x3cf5c28fu));
    precise float rough2 = rough*rough; precise float r4 = rough2*rough2;
    precise float aniso0 = 1.0-anisotropy; precise float a = max(aniso0,asfloat(0x3c23d70au)); precise float a2 = a*a;
    precise float cosine_axis = dot(axis,geometry.half_s); precise float cosine_axis2 = cosine_axis*cosine_axis;
    precise float a2_r4 = a2*r4; if (!first) { a2_r4=r4*a2; }
    precise float a2_r4_r4 = a2_r4*r4;
    precise float plane0 = 1.0-geometry.cos_n_squared; precise float plane = plane0-cosine_axis2;
    precise float axis_term = r4*cosine_axis2; precise float plane_term = a2_r4*plane;
    precise float distribution0 = plane_term+axis_term; precise float normal_term = a2_r4_r4*geometry.cos_n_squared;
    precise float distribution = distribution0+normal_term;
    precise float one_minus = 1.0-r4; precise float nv2 = view.nv*view.nv; precise float abs_nl2 = geometry.abs_nl*geometry.abs_nl;
    precise float view_mul = one_minus*nv2; precise float view_arg = view_mul+r4;
    precise float light_mul = one_minus*abs_nl2; precise float light_arg = light_mul+r4;
    if (!qcm_hair_2e3c_finite(r4) || !qcm_hair_2e3c_finite(a2) || !qcm_hair_2e3c_finite(distribution) || !qcm_hair_2e3c_finite(view_arg) || !qcm_hair_2e3c_finite(light_arg) || view_arg<=0.0 || light_arg<=0.0) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0);
    }
    // Source add nsw cannot overflow on finite positive float words after arithmetic shift.
    int view_word = (asint(view_arg)>>1u)+532487669;
    int light_word = (asint(light_arg)>>1u)+532487669;
    precise float view_approx = asfloat(view_word); precise float light_approx = asfloat(light_word);
    precise float view_weight = view_approx*geometry.abs_nl; precise float light_weight = light_approx*view.nv;
    precise float sum = view_weight+light_weight; precise float distribution2 = distribution*distribution;
    precise float twice = distribution2*2.0; precise float denominator0 = twice*sum;
    if (!qcm_hair_2e3c_finite(denominator0)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float denominator = max(denominator0,asfloat(0x00800000u)); precise float inv_denominator = 1.0/denominator;
    qcm_Hair2e3cScalar powered = qcm_hair_2e3c_s_power07489(r4,numeric_profile,p);
    if (powered.issues!=0u) { return powered; }
    precise float shift = scene84_z*asfloat(0x3ec074ebu); precise float shifted = powered.value+shift;
    if (!qcm_hair_2e3c_finite(shifted)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    int shifted_word = asint(shifted);
    if (shifted_word< -17624637) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_integer_domain,0.0); }
    precise float reciprocal = asfloat(2129859010u-asuint(shifted));
    precise float leading = a*r4; if (!first) { leading=r4*a; }
    precise float response0 = leading*inv_denominator; precise float response1 = response0*a2_r4_r4;
    precise float response2 = response1*powered.value; precise float value = response2*reciprocal;
    if (!qcm_hair_2e3c_finite(response0) || !qcm_hair_2e3c_finite(response1) || !qcm_hair_2e3c_finite(response2) || !qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}
// F11275..11276 and F4629/F6072 retain separate unfiltered G for lobe B.
qcm_Hair2e3cSLobes qcm_hair_2e3c_s_main_lobes(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cMainGeometry main, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p) {
    uint issues = qcm_hair_2e3c_s_neutral_issues(q,surface)|material_q.issues|view.issues|axes.issues|geometry.issues|main.issues|qcm_hair_2e3c_scalar_issues(p.scene84_z);
    if (issues!=0u) { return qcm_Hair2e3cSLobes_make(issues,0.0,0.0,((float3)(0.0))); }
    precise float multiplier = 1.0;
    if (!input.smoothness_mode.provided) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_missing,0.0,0.0,((float3)(0.0))); }
    if (input.smoothness_mode.value!=2) {
        uint multiplier_issues = qcm_hair_2e3c_scalar_issues(input.smoothness_multiplier);
        if (multiplier_issues!=0u) { return qcm_Hair2e3cSLobes_make(multiplier_issues,0.0,0.0,((float3)(0.0))); }
        multiplier=input.smoothness_multiplier.value;
    }
    precise float once_sat = qcm_hair_2e3c_sat(surface.local_g); precise float twice_sat = qcm_hair_2e3c_sat(once_sat);
    precise float second_g = multiplier*twice_sat;
    qcm_Hair2e3cScalar first_lobe = qcm_hair_2e3c_s_lobe(main.smoothness,axes.axis_a,axes.anisotropy,geometry,view,p.scene84_z.value,true,q.numeric_profile,p);
    qcm_Hair2e3cScalar second_lobe = qcm_hair_2e3c_s_lobe(second_g,axes.axis_b,axes.anisotropy,geometry,view,p.scene84_z.value,false,q.numeric_profile,p);
    qcm_Hair2e3cVec3 prefix = qcm_hair_2e3c_s_prefix72(material_q,surface);
    uint kernel = first_lobe.issues|second_lobe.issues|prefix.issues;
    if (kernel!=0u) { return qcm_Hair2e3cSLobes_make(kernel,0.0,0.0,((float3)(0.0))); }
    precise float3 weighted = prefix.value*first_lobe.value;
    precise float3 response = ((float3)(second_lobe.value))+weighted; // %9959 + weighted A, original B-first add
    if (!qcm_hair_2e3c_finite3(response)) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0,((float3)(0.0))); }
    return qcm_Hair2e3cSLobes_make(0u,first_lobe.value,second_lobe.value,response);
}
// F11551..11568/F11648..11717. Same original primary main gates as own D.
// Uses ambient PHI even when main t31 is different. Own film0 retains unsaturated Fresnel.
qcm_Hair2e3cContribution qcm_hair_2e3c_s_main(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSAmbient ambient, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cSharedMainCoat shared_main_coat) {
    uint prerequisite = qcm_hair_2e3c_s_neutral_issues(q,surface)|base.issues|material_q.issues|ambient.issues|material.issues;
    if (prerequisite!=0u) { return qcm_hair_2e3c_contribution_failure(prerequisite); }
    qcm_Hair2e3cMainGeometry main = shared_main;
    if (main.issues!=0u) { return qcm_hair_2e3c_contribution_failure(main.issues); }
    if (!main.enabled) { return qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))); }
    uint active_issues = axes.issues|qcm_hair_2e3c_scalar_issues(p.scene84_w);
    if (active_issues!=0u) { return qcm_hair_2e3c_contribution_failure(active_issues); }
    qcm_Hair2e3cSLobeGeometry geometry = qcm_hair_2e3c_s_lobe_geometry(surface,view,main,input.direction.value,input.control_w.value,p.scene84_w.value);
    qcm_Hair2e3cSLobes lobes = qcm_hair_2e3c_s_main_lobes(q,material_q,surface,view,axes,geometry,main,input,p);
    qcm_Hair2e3cScalar fraction = qcm_hair_2e3c_cached5(1.0-abs(main.lh),q.numeric_profile);
    if (!shared_main_coat.executed) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_qualification); }
    qcm_Hair2e3cScalar coat = shared_main_coat.result;
    uint kernel = lobes.issues|fraction.issues|coat.issues;
    if (kernel!=0u) { return qcm_hair_2e3c_contribution_failure(kernel); }
    precise float3 inverse_f0 = ((float3)(1.0))-surface.f0;
    precise float3 fresnel_mul = inverse_f0*fraction.value; precise float3 fresnel = fresnel_mul+surface.f0;
    precise float one_minus_coat = 1.0-coat.value;
    precise float3 coat_color = coat.value*material.coat_color;
    precise float3 response0 = fresnel*lobes.response; precise float3 response = response0*one_minus_coat;
    precise float3 phi_f0 = ambient.phi*surface.f0; precise float3 compensation = phi_f0*response;
    precise float3 with_coat = response+coat_color; precise float3 with_compensation = with_coat+compensation;
    precise float3 light_visibility = main.light*main.visibility;
    precise float3 incident = main.nl_soft*light_visibility; precise float3 product = incident*with_compensation;
    if (!qcm_hair_2e3c_finite3(fresnel) || !qcm_hair_2e3c_finite3(response) || !qcm_hair_2e3c_finite3(compensation) || !qcm_hair_2e3c_finite3(product)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float3 capped = min(product,((float3)(32255.0))); precise float3 value = capped*surface.coverage;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    return qcm_Hair2e3cContribution_make(0u,true,value);
}
// F11715..11717/%10143..45. Keep main + ambient operand order.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_incoming(qcm_Hair2e3cSAmbient ambient, qcm_Hair2e3cContribution main) {
    uint issues = ambient.issues|main.issues;
    if (issues!=0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    // A disabled main is source phi ambient unchanged, not 0+ambient arithmetic.
    if (!main.enabled) { return qcm_Hair2e3cVec3_make(0u,ambient.value); }
    precise float3 value = main.value+ambient.value;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}

// F7673..7730. Pure aux math/routing plan only: no u6/u7 write, clear or address.
// %105 is SV_Position.w. Keep word reciprocal and both original exp2 terms even maxMFP0.
qcm_Hair2e3cSAux qcm_hair_2e3c_s_aux(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3 mfp, qcm_Hair2e3cSAuxInputs p) {
    uint issues = qcm_hair_2e3c_s_neutral_issues(q,surface)|mfp.issues|qcm_hair_2e3c_scalar_issues(p.fragment_position_w)|qcm_hair_2e3c_scalar_issues(p.camera8_z)|qcm_hair_2e3c_scalar_issues(p.scene133_z)|qcm_hair_2e3c_vec2_issues(p.scene273_xy)|qcm_hair_2e3c_qualification_issues(p.same_sample_producer);
    if (issues!=0u) { return qcm_Hair2e3cSAux_make(issues,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    if (!qcm_hair_2e3c_finite3(mfp.value) || any(mfp.value<((float3)(0.0)))) { return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_range,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    precise float3 covered = mfp.value*surface.coverage;
    precise float max_gb = max(covered.y,covered.z); precise float maximum = max(covered.x,max_gb);
    int maximum_word = asint(maximum);
    if (maximum_word< -17624637) { return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_integer_domain,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    precise float reciprocal = asfloat(2129859010u-asuint(maximum));
    precise float scale0 = p.fragment_position_w.value*asfloat(0x3fe02757u);
    precise float scale1 = scale0*p.camera8_z.value; precise float scale2 = scale1*p.scene133_z.value;
    precise float distance = scale2*reciprocal;
    precise float exp0_argument = distance*asfloat(0xbfb8aa3bu);
    precise float exp0 = exp2(exp0_argument); precise float weighted0 = exp0*0.25;
    precise float exp1_argument = distance*asfloat(0xbef6384fu);
    precise float exp1 = exp2(exp1_argument); precise float weighted1 = exp1*0.75;
    precise float sum = weighted1+weighted0; precise float attenuation = qcm_hair_2e3c_sat(sum);
    precise float controlled = p.scene273_xy.value.x*attenuation;
    precise float inverse_y = 1.0-p.scene273_xy.value.y; precise float control = inverse_y+controlled;
    precise float gain = qcm_hair_2e3c_sat(control); precise float3 scaled = gain*covered;
    if (!qcm_hair_2e3c_finite3(covered) || !qcm_hair_2e3c_finite(scale0) || !qcm_hair_2e3c_finite(scale1) || !qcm_hair_2e3c_finite(scale2) || !qcm_hair_2e3c_finite(distance) || !qcm_hair_2e3c_finite(exp0_argument) || !qcm_hair_2e3c_finite(exp1_argument) || !qcm_hair_2e3c_finite(exp0) || !qcm_hair_2e3c_finite(exp1) || !qcm_hair_2e3c_finite(control) || !qcm_hair_2e3c_finite3(scaled)) {
        return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0)));
    }
    precise float max_scaled_gb = max(scaled.y,scaled.z); precise float max_scaled = max(scaled.x,max_scaled_gb);
    bool enabled = (max_scaled>0.0) && !(surface.mark>=1.0);
    precise float3 half_mfp_value = ((float3)(0.0)); precise float3 sqrt_cd = ((float3)(0.0));
    if (enabled) {
        precise float3 half0 = scaled*0.5;
        half_mfp_value=max(half0,((float3)(asfloat(0x3b808081u))));
        sqrt_cd=float3(sqrt(surface.cd.x), sqrt(surface.cd.y), sqrt(surface.cd.z));
    }
    return qcm_Hair2e3cSAux_make(0u,scaled,enabled,half_mfp_value,sqrt_cd);
}
// F12994..13117. Ordinary branch only, same sample/profile D and aux plan mandatory.
// Upper FMin caps preserve signed finite outputs. Alpha0 is RT alpha, NOT opacity.
// If aux.enabled, primary is S-only; renderer integration must restore the own aux
// coupling or explicitly present a standalone S reference. Never toggle aux off or
// add D back to call the original complete primary restored.
qcm_Hair2e3cSTerminal qcm_hair_2e3c_s_terminal(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3 incoming_s, qcm_Hair2e3cVec3 incoming_d, qcm_Hair2e3cScalarInput entity_scale, qcm_Hair2e3cSAux aux, qcm_Hair2e3cQualification same_sd_aux) {
    uint issues = qcm_hair_2e3c_s_neutral_issues(q,surface)|material_q.issues|incoming_s.issues|incoming_d.issues|aux.issues|qcm_hair_2e3c_scalar_issues(entity_scale)|qcm_hair_2e3c_qualification_issues(same_sd_aux);
    if (issues!=0u) { return qcm_Hair2e3cSTerminal_make(issues,((float4)(0.0)),((float4)(0.0)),false); }
    if ((q.runtime_flags&1u)!=0u || surface.mark!=0.0) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_unsupported,((float4)(0.0)),((float4)(0.0)),false); }
    if (!qcm_hair_2e3c_finite3(incoming_s.value) || !qcm_hair_2e3c_finite3(incoming_d.value) || !qcm_hair_2e3c_finite3(aux.scaled_mfp) || any(surface.cd<((float3)(0.0))) || any(surface.cd>((float3)(1.0)))) {
        return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_nonfinite|qcm_hair_2e3c_issue_range,((float4)(0.0)),((float4)(0.0)),false);
    }
    precise float max_scaled = max(aux.scaled_mfp.x,max(aux.scaled_mfp.y,aux.scaled_mfp.z));
    if (aux.enabled!=((max_scaled>0.0) && !(surface.mark>=1.0))) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_qualification,((float4)(0.0)),((float4)(0.0)),false); }
    precise float3 d_scaled = entity_scale.value*incoming_d.value;
    precise float s_g = entity_scale.value*incoming_s.value.y; precise float s_b = entity_scale.value*incoming_s.value.z;
    precise float sqrt_r = sqrt(surface.cd.x); precise float sqrt_g = sqrt(surface.cd.y); precise float sqrt_b = sqrt(surface.cd.z);
    precise float d_r = d_scaled.x*sqrt_r; precise float d_g = d_scaled.y*sqrt_g; precise float d_b = sqrt_b*d_scaled.z;
    precise float s_r = incoming_s.value.x*entity_scale.value;
    if (!qcm_hair_2e3c_finite3(d_scaled) || !qcm_hair_2e3c_finite(d_r) || !qcm_hair_2e3c_finite(d_g) || !qcm_hair_2e3c_finite(d_b) || !qcm_hair_2e3c_finite(s_r) || !qcm_hair_2e3c_finite(s_g) || !qcm_hair_2e3c_finite(s_b)) {
        return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0)),((float4)(0.0)),false);
    }
    precise float3 capped_d = float3(min(d_r,32255.0), min(d_g,32255.0), min(d_b,32255.0));
    precise float3 capped_s = float3(min(s_r,32255.0), min(s_g,32255.0), min(s_b,32255.0));
    uint aux_bit = select(aux.enabled, 128u, 0u);
    bool include_d = (aux_bit|(q.runtime_flags&128u))==0u;
    precise float3 primary = capped_s;
    if (include_d) {
        precise float3 extra_d = float3(capped_d.x*sqrt_r, capped_d.y*sqrt_g, capped_d.z*sqrt_b);
        primary=capped_s+extra_d;
    }
    if ((material_q.raw_r8.z&8192u)!=0u) { primary=((float3)(0.0)); } // original Target0-only bit13
    if (!qcm_hair_2e3c_finite3(primary)) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0)),((float4)(0.0)),false); }
    return qcm_Hair2e3cSTerminal_make(0u,float4(primary, 0.0),float4(capped_d, 0.0),aux.enabled);
}