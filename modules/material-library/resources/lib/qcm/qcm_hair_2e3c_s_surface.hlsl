// requires: qcm_hair_2e3c_diffuse
// SOURCE-ONLY own 2e3c first-layer/count1/neutral S INPUT candidate.
// Does not calculate complete S, frame scene7 response, cached .7489 lobes,
// Target0/Target1 terminals or u6/u7 effects. No bindings or entry point.
// Original PS DXBC: 2e3cdedc63350231f1e861807475cc264d8a4d00244445d9ba476fb2057e4f68.
// Nonzero issues mean UNCOMPUTED; zero payload is never valid-black fallback.
// Caller must use the exact existing own D qualification/frame/local surface,
// qualify original semantic endpoints, and sample required resources before discard.

struct qcm_Hair2e3cSProfileInputs {
    qcm_Hair2e3cWordsInput raw_r85; qcm_Hair2e3cWordsInput raw_r9;
    qcm_Hair2e3cWordsInput raw_r10; qcm_Hair2e3cWordsInput raw_r93;
    qcm_Hair2e3cQualification neutral_s_path;
};
qcm_Hair2e3cSProfileInputs qcm_Hair2e3cSProfileInputs_make(qcm_Hair2e3cWordsInput raw_r85, qcm_Hair2e3cWordsInput raw_r9, qcm_Hair2e3cWordsInput raw_r10, qcm_Hair2e3cWordsInput raw_r93, qcm_Hair2e3cQualification neutral_s_path) { qcm_Hair2e3cSProfileInputs result_struct = {raw_r85, raw_r9, raw_r10, raw_r93, neutral_s_path}; return result_struct; }struct qcm_Hair2e3cSQualification {
    uint issues; uint4 raw_r8; uint4 raw_r85; uint4 raw_r86;
    uint4 raw_r9; uint4 raw_r10; uint4 raw_r93;
};
qcm_Hair2e3cSQualification qcm_Hair2e3cSQualification_make(uint issues, uint4 raw_r8, uint4 raw_r85, uint4 raw_r86, uint4 raw_r9, uint4 raw_r10, uint4 raw_r93) { qcm_Hair2e3cSQualification result_struct = {issues, raw_r8, raw_r85, raw_r86, raw_r9, raw_r10, raw_r93}; return result_struct; }struct qcm_Hair2e3cSSamplePlan {
    uint issues; bool t78_required; bool t84_required; float2 uv;
};
qcm_Hair2e3cSSamplePlan qcm_Hair2e3cSSamplePlan_make(uint issues, bool t78_required, bool t84_required, float2 uv) { qcm_Hair2e3cSSamplePlan result_struct = {issues, t78_required, t84_required, uv}; return result_struct; }struct qcm_Hair2e3cSLocalInputs {
    qcm_Hair2e3cVec4Input t78; qcm_Hair2e3cQualification t78_sample;
    qcm_Hair2e3cVec4Input t84; qcm_Hair2e3cQualification t84_sample;
};
qcm_Hair2e3cSLocalInputs qcm_Hair2e3cSLocalInputs_make(qcm_Hair2e3cVec4Input t78, qcm_Hair2e3cQualification t78_sample, qcm_Hair2e3cVec4Input t84, qcm_Hair2e3cQualification t84_sample) { qcm_Hair2e3cSLocalInputs result_struct = {t78, t78_sample, t84, t84_sample}; return result_struct; }struct qcm_Hair2e3cSLocal {
    uint issues; float4 controls; float3 layer_mfp;
};
qcm_Hair2e3cSLocal qcm_Hair2e3cSLocal_make(uint issues, float4 controls, float3 layer_mfp) { qcm_Hair2e3cSLocal result_struct = {issues, controls, layer_mfp}; return result_struct; }struct qcm_Hair2e3cSAxes {
    uint issues; float3 basis_axis; float3 axis_a; float3 axis_b;
    float anisotropy;
};
qcm_Hair2e3cSAxes qcm_Hair2e3cSAxes_make(uint issues, float3 basis_axis, float3 axis_a, float3 axis_b, float anisotropy) { qcm_Hair2e3cSAxes result_struct = {issues, basis_axis, axis_a, axis_b, anisotropy}; return result_struct; }struct qcm_Hair2e3cSIrradiancePair {
    uint issues; float3 forward; float3 backward;
};
qcm_Hair2e3cSIrradiancePair qcm_Hair2e3cSIrradiancePair_make(uint issues, float3 forward, float3 backward) { qcm_Hair2e3cSIrradiancePair result_struct = {issues, forward, backward}; return result_struct; }qcm_Hair2e3cSQualification qcm_hair_2e3c_s_qualification_failure(uint issues) {
    return qcm_Hair2e3cSQualification_make(issues,((uint4)(0u)),((uint4)(0u)),((uint4)(0u)),((uint4)(0u)),((uint4)(0u)),((uint4)(0u)));
}
// Existing qualification enforces the native record and implemented D feature domain,
// layout 380/1/172/208, explicit actual loop-count1 and neutral runtime gates.
// Extra rows are not guessed from a display name or missing mesh channel.
qcm_Hair2e3cSQualification qcm_hair_2e3c_s_qualification(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSProfileInputs p) {
    uint issues = base.issues | qcm_hair_2e3c_qualification_issues(p.neutral_s_path);
    if (issues != 0u) { return qcm_hair_2e3c_s_qualification_failure(issues); }
    if (!p.raw_r85.provided || !p.raw_r9.provided || !p.raw_r10.provided || !p.raw_r93.provided) {
        return qcm_hair_2e3c_s_qualification_failure(qcm_hair_2e3c_issue_missing);
    }
    // The S transcription returns literal0 for E/coat outputs. Reject those
    // features rather than restrict independently consumed scalar coefficients.
    if ((p.raw_r85.value.x & (512u|131072u)) != 0u) {
        return qcm_hair_2e3c_s_qualification_failure(qcm_hair_2e3c_issue_unsupported);
    }
    return qcm_Hair2e3cSQualification_make(0u,base.raw_r8,p.raw_r85.value,base.raw_r86,p.raw_r9.value,p.raw_r10.value,p.raw_r93.value);
}
// F2629 t78 and F2713..2756 EXEC.y bit20 t84. Both use the existing ordered layer UV.
// Return a plan only: resource/SamplerState identity belongs to the caller, not this leaf.
qcm_Hair2e3cSSamplePlan qcm_hair_2e3c_s_sample_plan(qcm_Hair2e3cSQualification q, qcm_Hair2e3cUV uv) {
    uint issues = q.issues | uv.issues;
    if (issues != 0u) { return qcm_Hair2e3cSSamplePlan_make(issues,false,false,((float2)(0.0))); }
    return qcm_Hair2e3cSSamplePlan_make(0u,true,(q.raw_r85.y & 0x00100000u) != 0u,uv.value);
}
// F2638..2643 t78 MFP; flags.x bit24 selects B/R vs shared G.
// F2757..2776 t84 RG raw, B/A times R93.x low/high F16 respectively.
// Inactive t84 branch is the original four literals0; ignore absent t84 only here.
qcm_Hair2e3cSLocal qcm_hair_2e3c_s_local(qcm_Hair2e3cSQualification q, qcm_Hair2e3cSLocalInputs input) {
    uint issues = q.issues | qcm_hair_2e3c_vec4_issues(input.t78) | qcm_hair_2e3c_qualification_issues(input.t78_sample);
    if (issues != 0u) { return qcm_Hair2e3cSLocal_make(issues,((float4)(0.0)),((float3)(0.0))); }
    if (any(input.t78.value < ((float4)(0.0))) || any(input.t78.value > ((float4)(1.0)))) {
        return qcm_Hair2e3cSLocal_make(qcm_hair_2e3c_issue_range,((float4)(0.0)),((float3)(0.0)));
    }
    precise float side_b = select((q.raw_r85.x & 0x01000000u) != 0u, input.t78.value.z, input.t78.value.y);
    precise float side_r = select((q.raw_r85.x & 0x01000000u) != 0u, input.t78.value.x, input.t78.value.y);
    uint gain_byte = (q.raw_r86.z >> 16u) & 255u;
    precise float gain = float(gain_byte)*asfloat(0x3c008081u);
    precise float3 mfp = float3(side_r*gain, input.t78.value.y*gain, side_b*gain);
    precise float4 controls = ((float4)(0.0));
    if ((q.raw_r85.y & 0x00100000u) != 0u) {
        uint t84_issues = qcm_hair_2e3c_vec4_issues(input.t84) | qcm_hair_2e3c_qualification_issues(input.t84_sample);
        if (t84_issues != 0u) { return qcm_Hair2e3cSLocal_make(t84_issues,((float4)(0.0)),((float3)(0.0))); }
        if (any(input.t84.value < ((float4)(0.0))) || any(input.t84.value > ((float4)(1.0)))) {
            return qcm_Hair2e3cSLocal_make(qcm_hair_2e3c_issue_range,((float4)(0.0)),((float3)(0.0)));
        }
        precise float2 gains = float2(f16tof32((q.raw_r93.x) & 65535u), f16tof32((q.raw_r93.x) >> 16u));
        precise float anisotropy = gains.x*input.t84.value.z;
        precise float normal_mix = gains.y*input.t84.value.w;
        controls = float4(input.t84.value.x, input.t84.value.y, anisotropy, normal_mix);
    }
    if (!qcm_hair_2e3c_finite3(mfp) || !qcm_hair_2e3c_finite4(controls)) {
        return qcm_Hair2e3cSLocal_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0)),((float3)(0.0)));
    }
    return qcm_Hair2e3cSLocal_make(0u,controls,mfp);
}
// F4599..4601/F4615..4617 preserve vector * reciprocal operand order.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_normalize_rhs(float3 x) {
    precise float l2 = dot(x,x);
    if (!qcm_hair_2e3c_finite3(x) || !qcm_hair_2e3c_finite(l2)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_nonfinite,((float3)(0.0))); }
    if (l2 <= 0.0) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_normalization,((float3)(0.0))); }
    precise float inv = rsqrt(l2); precise float3 value = x*inv;
    if (!qcm_hair_2e3c_finite(inv) || !qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}

// F4580..4628. X offset original LLVM BFEFFF2E40000000 = exact F32 bf7ff972.
// T/B are original varying-derived frame endpoints (tb_multiplier1), not new axes.
// mapped normal is the existing neutral surface normal, before excluded overlays.
qcm_Hair2e3cSAxes qcm_hair_2e3c_s_axes(qcm_Hair2e3cSQualification q, qcm_Hair2e3cFrame frame, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cSLocal local) {
    uint issues = q.issues | frame.issues | surface.issues | local.issues;
    if (issues != 0u) { return qcm_Hair2e3cSAxes_make(issues,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0); }
    precise float twice_x = local.controls.x*2.0; precise float twice_y = local.controls.y*2.0;
    precise float y = twice_y + -1.0; precise float x = twice_x + asfloat(0xbf7ff972u);
    precise float xy2 = dot(float2(x, y),float2(x, y));
    if (!qcm_hair_2e3c_finite(xy2) || xy2 <= 0.0) {
        return qcm_Hair2e3cSAxes_make(qcm_hair_2e3c_issue_normalization,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0);
    }
    precise float inv_xy = rsqrt(xy2); precise float dx = inv_xy*x; precise float dy = inv_xy*y;
    precise float3 from_t = dx*frame.tangent; precise float3 from_b = dy*frame.bitangent;
    qcm_Hair2e3cVec3 basis = qcm_hair_2e3c_s_normalize_rhs(from_t+from_b);
    if (basis.issues != 0u) { return qcm_Hair2e3cSAxes_make(basis.issues,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0); }
    precise float prefix_bias = asfloat(q.raw_r9.w);
    precise float a_gain = prefix_bias+local.controls.w;
    precise float3 a_normal = a_gain*surface.normal;
    qcm_Hair2e3cVec3 axis_a = qcm_hair_2e3c_s_normalize_rhs(a_normal+basis.value);
    precise float3 b_normal = surface.normal*local.controls.w;
    qcm_Hair2e3cVec3 axis_b = qcm_hair_2e3c_normalize(basis.value+b_normal);
    uint axis_issues = axis_a.issues | axis_b.issues;
    if (axis_issues != 0u) { return qcm_Hair2e3cSAxes_make(axis_issues,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0); }
    return qcm_Hair2e3cSAxes_make(0u,basis.value,axis_a.value,axis_b.value,local.controls.z);
}
// F4522..4553: original R8.x bit17 Cd/maxCd word recipe. No ordinary reciprocal.
// cached_word qualification is explicit and independent from neutral input qualification.
// maxCd<=0 selects original reciprocal0; this is not an input-failure fallback.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_mfp(qcm_Hair2e3cSQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cSLocal local, qcm_Hair2e3cQualification cached_word) {
    uint issues = q.issues | surface.issues | local.issues | qcm_hair_2e3c_qualification_issues(cached_word);
    if (issues != 0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    if (any(surface.cd < ((float3)(0.0))) || any(surface.cd > ((float3)(1.0))) || any(local.layer_mfp < ((float3)(0.0)))) {
        return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_range,((float3)(0.0)));
    }
    precise float3 value = local.layer_mfp;
    if ((q.raw_r8.x & 0x00020000u) != 0u) {
        precise float max_gb = max(surface.cd.y,surface.cd.z);
        precise float max_cd = max(surface.cd.x,max_gb);
        precise float reciprocal = 0.0;
        if (max_cd > 0.0) { reciprocal = asfloat(0x7ef311c2u-asuint(max_cd)); }
        precise float3 product = surface.cd*local.layer_mfp;
        value = product*reciprocal;
    }
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}
// F11529..11544: byte72 is a raw BufferLoad row, never a texture sample.
// Leaves the unavailable own .7489 first/second-lobe responses outside this candidate.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_prefix72(qcm_Hair2e3cSQualification q, qcm_Hair2e3cLocalSurface surface) {
    uint issues = q.issues | surface.issues;
    if (issues != 0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    precise float4 prefix = asfloat(q.raw_r10);
    precise float3 scaled = prefix.w*surface.cd;
    precise float3 value = scaled+prefix.xyz;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}
// F7763..7802. Original normalized away-view endpoint, not final RGB or camera guess.
// Keep explicit products/subtractions of the two cross-equivalent constructions.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_back_direction(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cVec3Input away_view, qcm_Hair2e3cQualification original_view) {
    uint issues = surface.issues | axes.issues | qcm_hair_2e3c_vec3_issues(away_view) | qcm_hair_2e3c_qualification_issues(original_view);
    if (issues != 0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    precise float3 a = axes.axis_a; precise float3 v = away_view.value; precise float3 n = surface.normal;
    precise float cx0 = a.z*v.y; precise float cx1 = a.y*v.z; precise float cx = cx0-cx1;
    precise float cy0 = a.x*v.z; precise float cy1 = a.z*v.x; precise float cy = cy0-cy1;
    precise float cz0 = a.y*v.x; precise float cz1 = a.x*v.y; precise float cz = cz0-cz1;
    precise float tx0 = cy*a.z; precise float tx1 = cz*a.y; precise float tx2 = tx0-tx1; precise float tx = tx2-n.x;
    precise float ty0 = cz*a.x; precise float ty1 = cx*a.z; precise float ty2 = ty0-ty1; precise float ty = ty2-n.y;
    precise float tz0 = cx*a.y; precise float tz1 = cy*a.x; precise float tz2 = tz0-tz1; precise float tz = tz2-n.z;
    precise float3 scaled = float3(tx, ty, tz)*axes.anisotropy;
    qcm_Hair2e3cVec3 bent = qcm_hair_2e3c_normalize(scaled+n);
    if (bent.issues != 0u) { return bent; }
    precise float view_dot = dot(v,bent.value); precise float twice_dot = view_dot*2.0;
    precise float3 projected = twice_dot*bent.value; precise float3 value = v-projected;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}

// Independent own back producer. Common SH-moment prefix is copied from own D front;
// terminal branch is own F7908..7911/F7933..7962/F8037..8073. Mode<1, scene724.x0.
qcm_Hair2e3cVec3 qcm_hair_2e3c_s_back_producer(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFrame frame, qcm_Hair2e3cFrontInputs input, qcm_Hair2e3cVec3 back_direction) {
    uint issues = back_direction.issues | surface.issues | frame.issues | qcm_hair_2e3c_vec3_issues(input.selfvis0) |
        qcm_hair_2e3c_scalar_issues(input.selfvis1) | qcm_hair_2e3c_vec3_issues(input.irradz) |
        qcm_hair_2e3c_vec3_issues(input.highlight_dir_vis) | qcm_hair_2e3c_scalar_issues(input.scene42_y) |
        qcm_hair_2e3c_scalar_issues(input.scene30_x) | qcm_hair_2e3c_scalar_issues(input.scene30_y) |
        qcm_hair_2e3c_qualification_issues(input.original_varyings);
    if (issues != 0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    if (!input.scene30_w.provided || !input.scene724_x.provided) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_missing,((float3)(0.0))); }
    if (input.scene42_y.value >= 1.0 || input.scene724_x.value != 0) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_unsupported,((float3)(0.0))); }
    // Preview domain keeps both original exponent bit patterns normal and finite.
    // Original integer RAW lane, never numeric conversion from a float uniform.
    if (input.scene30_w.value < -126 || input.scene30_w.value > 126) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_integer_domain,((float3)(0.0))); }
    if (input.selfvis1.value < 0.0 || input.selfvis1.value > 1.0 || input.scene30_x.value < 0.0 || input.scene30_y.value < 0.0 || any(input.irradz.value.yz < ((float2)(0.0)))) {
        return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_range,((float3)(0.0)));
    }
    precise float3 self_signed = input.selfvis0.value*frame.face_sign;
    precise float self_x2 = self_signed.x*self_signed.x; precise float self_y2 = self_signed.y*self_signed.y;
    precise float self_xy2 = self_y2+self_x2; precise float self_z2 = self_signed.z*self_signed.z;
    precise float self_l2 = self_xy2+self_z2;
    if (!qcm_hair_2e3c_finite(self_l2)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float self_length = sqrt(self_l2);
    precise float3 self_normal = ((float3)(0.0)); // F550..552 ORIGINAL zero-length branch
    if (self_length != 0.0) {
        qcm_Hair2e3cVec3 normalized = qcm_hair_2e3c_normalize(self_signed);
        if (normalized.issues != 0u) { return normalized; }
        self_normal = normalized.value;
    }
    precise float3 ng = frame.ng;
    precise float initial_dot_zero = dot(ng,((float3)(0.0))); // F7494, preserve original endpoint
    precise float initial_scalar = initial_dot_zero+2.0;
    precise float3 initial_vector = ng; // F7496..7498: same Rsqrt*N as frame.ng
    precise float self_scalar = input.selfvis1.value*2.0;
    precise float3 self_vector = self_normal*input.selfvis1.value;
    precise float self_dot = dot(self_vector,ng); precise float self_sat = qcm_hair_2e3c_sat(self_dot);
    precise float occl_limit = min(1.0,self_sat); // mode<1 %6386=1
    precise float difference_scalar = initial_scalar-self_scalar;
    precise float3 difference_vector = initial_vector-self_vector;
    precise float combined_scalar = difference_scalar+0.0;
    precise float3 combined_vector = difference_vector+((float3)(0.0)); // %6387..6390 original selected0
    precise float numerator = 1.0-occl_limit;
    precise float denominator0 = 2.0-1.0; precise float denominator = denominator0-self_sat;
    if (denominator == 0.0 || !qcm_hair_2e3c_finite(denominator)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float ratio_pre = numerator/denominator;
    if (!qcm_hair_2e3c_finite(ratio_pre)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float ratio = qcm_hair_2e3c_sat(ratio_pre);
    precise float removed_scalar = ratio*combined_scalar; precise float3 removed_vector = ratio*combined_vector;
    precise float moment_scalar = initial_scalar-removed_scalar;
    precise float3 moment_vector = initial_vector-removed_vector;
    precise float moment_dot = dot(ng,moment_vector);
    precise float scalar2 = moment_scalar*2.0; precise float dot3 = moment_dot*3.0;
    precise float sh_scalar = scalar2-dot3; // %6453
    precise float dot6 = moment_dot*6.0; precise float scalar3 = moment_scalar*3.0;
    precise float longitudinal = dot6-scalar3;
    precise float3 ng_long = longitudinal*ng; precise float3 ng_dot = moment_dot*ng;
    precise float3 tangent_moment = moment_vector-ng_dot;
    precise float3 tangent_gain = tangent_moment*1.5;
    precise float3 sh_vector = ng_long+tangent_gain; // %6469..6471
    precise float sh_dot = dot(ng,sh_vector); // %6592
    precise float occl_min = min(surface.occlusion,occl_limit); // %6593
    if (surface.occlusion < occl_limit) {
        precise float two_thirds = asfloat(0x3f2aaaabu);
        precise float parallel = sh_dot*two_thirds;
        precise float3 original_parallel = sh_dot*ng;
        precise float3 tangent0 = sh_vector-original_parallel;
        precise float3 tangent = tangent0*two_thirds;
        precise float delta = surface.occlusion-occl_limit;
        precise float adjusted_scalar = sh_scalar+delta;
        precise float twice_scalar = adjusted_scalar*2.0;
        precise float adjusted_dot = sh_dot+twice_scalar;
        precise float sum_scalar = adjusted_scalar+parallel;
        precise float3 sum_parallel = sum_scalar*ng;
        precise float3 adjusted_vector = sum_parallel+tangent;
        precise float adjusted_ng_dot = dot(ng,adjusted_vector);
        sh_scalar = adjusted_dot*2.0-adjusted_ng_dot*3.0;
        precise float adjusted_long = adjusted_ng_dot*6.0-adjusted_dot*3.0;
        precise float3 adjusted_ng_long = adjusted_long*ng;
        precise float3 adjusted_ng_parallel = adjusted_ng_dot*ng;
        precise float3 adjusted_tangent = adjusted_vector-adjusted_ng_parallel;
        precise float3 adjusted_tangent_gain = adjusted_tangent*1.5;
        sh_vector = adjusted_ng_long+adjusted_tangent_gain;
    }
    if (!qcm_hair_2e3c_finite(sh_scalar) || !qcm_hair_2e3c_finite3(sh_vector)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float final_dot = dot(sh_vector,ng); // %6644
    precise float sh_half = sh_scalar*0.5;
    precise float final_gain1 = final_dot*asfloat(0x3e371555u);
    precise float sh_offset = final_gain1+sh_half; // %6647
    precise float final_gain2 = final_dot*asfloat(0x3d838000u);
    precise float sh_direction_scale = final_gain2+sh_half;
    precise float3 sh_direction0 = sh_direction_scale*ng;
    precise float3 sh_direction1 = sh_vector*asfloat(0x3ed8eaabu);
    precise float3 sh_direction = sh_direction0+sh_direction1; // %6656..6658
    precise float3 back = back_direction.value;
    precise float back_ng = dot(back,ng); precise float back_half = back_ng*0.5; precise float back_shift = back_half+0.5;
    precise float back_sat = qcm_hair_2e3c_sat(back_shift);
    precise float3 material_max = max(surface.cd,surface.f0);
    precise float back_sh_dot = dot(sh_direction,back);
    precise float back_delta0 = back_sat-sh_offset; precise float back_delta = back_delta0-back_sh_dot;
    precise float back_delta_sat = qcm_hair_2e3c_sat(back_delta);
    precise float3 material_back_term = back_delta_sat*material_max;
    precise float back_inv = qcm_hair_2e3c_sat(1.0-back_sat);
    precise float3 normal_back_term = back_inv*material_max;
    precise float3 material_back = normal_back_term+material_back_term;
    precise float one_minus_occl = 1.0-occl_min;
    precise float highlight_dot = dot(ng,input.highlight_dir_vis.value);
    precise float highlight_sat = qcm_hair_2e3c_sat(highlight_dot);
    precise float highlight_delta = highlight_sat-highlight_dot;
    precise float3 highlight_correction = highlight_delta*ng;
    precise float3 highlight = highlight_correction+input.highlight_dir_vis.value;
    precise float highlight_inv = 1.0-highlight_sat;
    qcm_Hair2e3cVec3 highlight_normal = qcm_hair_2e3c_normalize(highlight);
    if (highlight_normal.issues != 0u) { return highlight_normal; }
    precise float highlight_sh_dot = dot(sh_vector,highlight_normal.value);
    precise float highlight_sh = highlight_sh_dot+sh_scalar;
    precise float highlight_sh_sat = qcm_hair_2e3c_sat(highlight_sh);
    precise float highlight_limit0 = highlight_inv*one_minus_occl;
    precise float highlight_limit = highlight_limit0+occl_min;
    precise float highlight_response = min(highlight_sh_sat,highlight_limit);
    precise float back_highlight = max(dot(back,highlight),0.0);
    precise float back_moment = back_sh_dot+sh_offset;
    precise float back_mapped_sat = qcm_hair_2e3c_sat(back_moment);
    precise float back_low = back_mapped_sat*highlight_inv;
    precise float back_high = back_highlight*highlight_response;
    precise float back_response = back_low+back_high;
    precise float3 irrad = float3(abs(input.irradz.value.x), input.irradz.value.y, input.irradz.value.z);
    precise float3 back_add = ((float3)(back_response))+material_back;
    precise float3 back_times_irrad = back_add*irrad;
    precise float3 selected_screen_back = ((float3)(0.0)); // F8005..8007 original selected literals
    precise float3 back_before_scale = back_times_irrad+selected_screen_back;
    uint exponent_word = (asuint(input.scene30_w.value)<<23u)+1065353216u;
    precise float exponent_scale = asfloat(exponent_word);
    precise float lighting_scale = exponent_scale*input.scene30_x.value;
    precise float3 value = back_before_scale*lighting_scale;
    if (!qcm_hair_2e3c_finite3(sh_direction) || !qcm_hair_2e3c_finite3(material_back) ||
        !qcm_hair_2e3c_finite3(highlight) || !qcm_hair_2e3c_finite3(back_before_scale) ||
        !qcm_hair_2e3c_finite(lighting_scale) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)));
    }
    return qcm_Hair2e3cVec3_make(0u,value);
}
// Forward and backward remain independent SSA producers. No front/back substitution.
qcm_Hair2e3cSIrradiancePair qcm_hair_2e3c_s_irradiance_pair(qcm_Hair2e3cSQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFrame frame, qcm_Hair2e3cFrontInputs input, qcm_Hair2e3cVec3 back_direction, qcm_Hair2e3cVec3 forward) {
    if (q.issues != 0u) { return qcm_Hair2e3cSIrradiancePair_make(q.issues,((float3)(0.0)),((float3)(0.0))); }
    qcm_Hair2e3cVec3 backward = qcm_hair_2e3c_s_back_producer(surface,frame,input,back_direction);
    uint issues = forward.issues | backward.issues;
    if (issues != 0u) { return qcm_Hair2e3cSIrradiancePair_make(issues,((float3)(0.0)),((float3)(0.0))); }
    return qcm_Hair2e3cSIrradiancePair_make(0u,forward.value,backward.value);
}