// requires: qcm_cached_numeric
// Own 2e3c ordinary Target1 D. Explicit runtime and numeric-profile qualifications.
// PS DXBC SHA 2e3cdedc63350231f1e861807475cc264d8a4d00244445d9ba476fb2057e4f68.
// F references name the immutable complete original PS text copied in inputs/review.
// Caller owns exact identity, native samples/views/samplers, sample coverage and
// original varying semantics. No texture, binding, entry point or renderer default.
// Failed payloads are uncomputed and MUST NOT be written as valid black D.
// No complete S, u6/u7, local-list, weather, screen occlusion or owner-path claim.
// All aggregate results are immutable constructors; only scalar/vector locals mutate.
// Cached power5 profile1 retains the original DXIL signed32 conversion domain.
// Profile2 selects own original SM120 fixed5 cached static correspondence plus
// official unknown-input primitive inference, not an original GPU observation.
// Own preceding F32/intrinsic/fusion/FTZ and whole shader boundary remains.

static const uint qcm_hair_2e3c_issue_nonfinite = 1u;
static const uint qcm_hair_2e3c_issue_missing = 2u;
static const uint qcm_hair_2e3c_issue_profile = 4u;
static const uint qcm_hair_2e3c_issue_qualification = 8u;
static const uint qcm_hair_2e3c_issue_normalization = 16u;
static const uint qcm_hair_2e3c_issue_integer_domain = 32u;
static const uint qcm_hair_2e3c_issue_numeric_domain = 64u;
static const uint qcm_hair_2e3c_issue_range = 128u;
static const uint qcm_hair_2e3c_issue_unsupported = 256u;

struct qcm_Hair2e3cScalarInput { bool provided; float value; };
qcm_Hair2e3cScalarInput qcm_Hair2e3cScalarInput_make(bool provided, float value) { qcm_Hair2e3cScalarInput result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cVec2Input { bool provided; float2 value; };
qcm_Hair2e3cVec2Input qcm_Hair2e3cVec2Input_make(bool provided, float2 value) { qcm_Hair2e3cVec2Input result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cVec3Input { bool provided; float3 value; };
qcm_Hair2e3cVec3Input qcm_Hair2e3cVec3Input_make(bool provided, float3 value) { qcm_Hair2e3cVec3Input result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cVec4Input { bool provided; float4 value; };
qcm_Hair2e3cVec4Input qcm_Hair2e3cVec4Input_make(bool provided, float4 value) { qcm_Hair2e3cVec4Input result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cWordInput { bool provided; uint value; };
qcm_Hair2e3cWordInput qcm_Hair2e3cWordInput_make(bool provided, uint value) { qcm_Hair2e3cWordInput result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cIntInput { bool provided; int value; };
qcm_Hair2e3cIntInput qcm_Hair2e3cIntInput_make(bool provided, int value) { qcm_Hair2e3cIntInput result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cWordsInput { bool provided; uint4 value; };
qcm_Hair2e3cWordsInput qcm_Hair2e3cWordsInput_make(bool provided, uint4 value) { qcm_Hair2e3cWordsInput result_struct = {provided, value}; return result_struct; }struct qcm_Hair2e3cQualification { bool provided; bool qualified; };
qcm_Hair2e3cQualification qcm_Hair2e3cQualification_make(bool provided, bool qualified) { qcm_Hair2e3cQualification result_struct = {provided, qualified}; return result_struct; }struct qcm_Hair2e3cScalar { uint issues; float value; };
qcm_Hair2e3cScalar qcm_Hair2e3cScalar_make(uint issues, float value) { qcm_Hair2e3cScalar result_struct = {issues, value}; return result_struct; }struct qcm_Hair2e3cVec3 { uint issues; float3 value; };
qcm_Hair2e3cVec3 qcm_Hair2e3cVec3_make(uint issues, float3 value) { qcm_Hair2e3cVec3 result_struct = {issues, value}; return result_struct; }struct qcm_Hair2e3cUV { uint issues; float2 value; };
qcm_Hair2e3cUV qcm_Hair2e3cUV_make(uint issues, float2 value) { qcm_Hair2e3cUV result_struct = {issues, value}; return result_struct; }struct qcm_Hair2e3cContribution { uint issues; bool enabled; float3 value; };
qcm_Hair2e3cContribution qcm_Hair2e3cContribution_make(uint issues, bool enabled, float3 value) { qcm_Hair2e3cContribution result_struct = {issues, enabled, value}; return result_struct; }struct qcm_Hair2e3cTarget1 { uint issues; float4 value; };
qcm_Hair2e3cTarget1 qcm_Hair2e3cTarget1_make(uint issues, float4 value) { qcm_Hair2e3cTarget1 result_struct = {issues, value}; return result_struct; }struct qcm_Hair2e3cProfileInputs {
    qcm_Hair2e3cQualification identity; // provider verifies native PS/VS and record inputs
    qcm_Hair2e3cWordInput original_loop_count; // original material byte36, not header count
    qcm_Hair2e3cWordsInput raw_r8;
    qcm_Hair2e3cWordsInput raw_r85;
    qcm_Hair2e3cWordsInput raw_r86;
    qcm_Hair2e3cWordsInput raw_r88;
    qcm_Hair2e3cWordsInput raw_r89;
    qcm_Hair2e3cScalarInput prefix_g; // original R9.z, consumed instance coefficient
    qcm_Hair2e3cWordInput instance_prefix_flags; // t24 low byte %176, F506..509
    qcm_Hair2e3cWordInput layer_instance_flags; // DIFFERENT t8 byte192+4*k %866, F1250..1251
    qcm_Hair2e3cWordInput scene24_flags;
    qcm_Hair2e3cIntInput local_enable; // cb3[71].x; explicit authored inactive0
    qcm_Hair2e3cQualification neutral_runtime_features; // original overlays/weather/prefix endpoints selected
    qcm_Hair2e3cQualification owner_coverage; // deb7/native PSO/sample semantics, not generic fragment alpha
    qcm_Hair2e3cQualification cached_word_profile; // explicit selected word-kernel qualification
    qcm_Hair2e3cWordInput numeric_profile; // 1: DXIL-domain, 2: own SM120 cached static inference
};
qcm_Hair2e3cProfileInputs qcm_Hair2e3cProfileInputs_make(qcm_Hair2e3cQualification identity, qcm_Hair2e3cWordInput original_loop_count, qcm_Hair2e3cWordsInput raw_r8, qcm_Hair2e3cWordsInput raw_r85, qcm_Hair2e3cWordsInput raw_r86, qcm_Hair2e3cWordsInput raw_r88, qcm_Hair2e3cWordsInput raw_r89, qcm_Hair2e3cScalarInput prefix_g, qcm_Hair2e3cWordInput instance_prefix_flags, qcm_Hair2e3cWordInput layer_instance_flags, qcm_Hair2e3cWordInput scene24_flags, qcm_Hair2e3cIntInput local_enable, qcm_Hair2e3cQualification neutral_runtime_features, qcm_Hair2e3cQualification owner_coverage, qcm_Hair2e3cQualification cached_word_profile, qcm_Hair2e3cWordInput numeric_profile) { qcm_Hair2e3cProfileInputs result_struct = {identity, original_loop_count, raw_r8, raw_r85, raw_r86, raw_r88, raw_r89, prefix_g, instance_prefix_flags, layer_instance_flags, scene24_flags, local_enable, neutral_runtime_features, owner_coverage, cached_word_profile, numeric_profile}; return result_struct; }struct qcm_Hair2e3cMaterialQualification {
    uint issues; uint4 raw_r8; uint4 raw_r86; uint4 raw_r88; float prefix_g; uint numeric_profile;
};
qcm_Hair2e3cMaterialQualification qcm_Hair2e3cMaterialQualification_make(uint issues, uint4 raw_r8, uint4 raw_r86, uint4 raw_r88, float prefix_g, uint numeric_profile) { qcm_Hair2e3cMaterialQualification result_struct = {issues, raw_r8, raw_r86, raw_r88, prefix_g, numeric_profile}; return result_struct; }struct qcm_Hair2e3cFrameInputs {
    qcm_Hair2e3cVec3Input normal; qcm_Hair2e3cVec4Input tangent;
    bool front_face_provided; bool front_face;
    qcm_Hair2e3cQualification original_varyings;
};
qcm_Hair2e3cFrameInputs qcm_Hair2e3cFrameInputs_make(qcm_Hair2e3cVec3Input normal, qcm_Hair2e3cVec4Input tangent, bool front_face_provided, bool front_face, qcm_Hair2e3cQualification original_varyings) { qcm_Hair2e3cFrameInputs result_struct = {normal, tangent, front_face_provided, front_face, original_varyings}; return result_struct; }struct qcm_Hair2e3cFrame {
    uint issues; float face_sign; float3 signed_normal; float3 tangent; float3 bitangent; float3 ng;
};
qcm_Hair2e3cFrame qcm_Hair2e3cFrame_make(uint issues, float face_sign, float3 signed_normal, float3 tangent, float3 bitangent, float3 ng) { qcm_Hair2e3cFrame result_struct = {issues, face_sign, signed_normal, tangent, bitangent, ng}; return result_struct; }struct qcm_Hair2e3cLocalInputs {
    qcm_Hair2e3cVec4Input t71; qcm_Hair2e3cVec4Input t72;
    qcm_Hair2e3cQualification t71_native_sample; qcm_Hair2e3cQualification t72_native_sample;
    qcm_Hair2e3cVec3Input instance_tint;
};
qcm_Hair2e3cLocalInputs qcm_Hair2e3cLocalInputs_make(qcm_Hair2e3cVec4Input t71, qcm_Hair2e3cVec4Input t72, qcm_Hair2e3cQualification t71_native_sample, qcm_Hair2e3cQualification t72_native_sample, qcm_Hair2e3cVec3Input instance_tint) { qcm_Hair2e3cLocalInputs result_struct = {t71, t72, t71_native_sample, t72_native_sample, instance_tint}; return result_struct; }struct qcm_Hair2e3cLocalSurface {
    uint issues; float3 cd; float3 f0; float3 normal;
    float local_g; float prepared_g; float occlusion; float coverage;
    float micro_override; float film; float coat_exponent; float coat_amount; float extra; float mark; uint numeric_profile;
};
qcm_Hair2e3cLocalSurface qcm_Hair2e3cLocalSurface_make(uint issues, float3 cd, float3 f0, float3 normal, float local_g, float prepared_g, float occlusion, float coverage, float micro_override, float film, float coat_exponent, float coat_amount, float extra, float mark, uint numeric_profile) { qcm_Hair2e3cLocalSurface result_struct = {issues, cd, f0, normal, local_g, prepared_g, occlusion, coverage, micro_override, film, coat_exponent, coat_amount, extra, mark, numeric_profile}; return result_struct; }struct qcm_Hair2e3cFilterInputs {
    qcm_Hair2e3cVec3Input coarse_dx_ng; qcm_Hair2e3cVec3Input coarse_dy_ng;
    qcm_Hair2e3cScalarInput camera9_z; qcm_Hair2e3cQualification original_coarse_semantics;
};
qcm_Hair2e3cFilterInputs qcm_Hair2e3cFilterInputs_make(qcm_Hair2e3cVec3Input coarse_dx_ng, qcm_Hair2e3cVec3Input coarse_dy_ng, qcm_Hair2e3cScalarInput camera9_z, qcm_Hair2e3cQualification original_coarse_semantics) { qcm_Hair2e3cFilterInputs result_struct = {coarse_dx_ng, coarse_dy_ng, camera9_z, original_coarse_semantics}; return result_struct; }struct qcm_Hair2e3cFilter { uint issues; float roughness; float smoothness; };
qcm_Hair2e3cFilter qcm_Hair2e3cFilter_make(uint issues, float roughness, float smoothness) { qcm_Hair2e3cFilter result_struct = {issues, roughness, smoothness}; return result_struct; }struct qcm_Hair2e3cView { uint issues; float3 away; float nv_raw; float nv; };
qcm_Hair2e3cView qcm_Hair2e3cView_make(uint issues, float3 away, float nv_raw, float nv) { qcm_Hair2e3cView result_struct = {issues, away, nv_raw, nv}; return result_struct; }struct qcm_Hair2e3cFrontInputs {
    qcm_Hair2e3cVec3Input selfvis0; qcm_Hair2e3cScalarInput selfvis1;
    qcm_Hair2e3cVec3Input irradz; qcm_Hair2e3cVec3Input highlight_dir_vis;
    qcm_Hair2e3cScalarInput scene42_y; // first bounded profile <1, original screen-inactive branch
    qcm_Hair2e3cScalarInput scene30_x; qcm_Hair2e3cScalarInput scene30_y;
    qcm_Hair2e3cIntInput scene30_w; // original RAW integer exponent lane
    qcm_Hair2e3cIntInput scene724_x; // exact authored inactive0, not missing ->0
    qcm_Hair2e3cQualification original_varyings;
};
qcm_Hair2e3cFrontInputs qcm_Hair2e3cFrontInputs_make(qcm_Hair2e3cVec3Input selfvis0, qcm_Hair2e3cScalarInput selfvis1, qcm_Hair2e3cVec3Input irradz, qcm_Hair2e3cVec3Input highlight_dir_vis, qcm_Hair2e3cScalarInput scene42_y, qcm_Hair2e3cScalarInput scene30_x, qcm_Hair2e3cScalarInput scene30_y, qcm_Hair2e3cIntInput scene30_w, qcm_Hair2e3cIntInput scene724_x, qcm_Hair2e3cQualification original_varyings) { qcm_Hair2e3cFrontInputs result_struct = {selfvis0, selfvis1, irradz, highlight_dir_vis, scene42_y, scene30_x, scene30_y, scene30_w, scene724_x, original_varyings}; return result_struct; }struct qcm_Hair2e3cProbeInputs {
    qcm_Hair2e3cScalarInput entity16; // t11 byte16
    qcm_Hair2e3cVec4Input probe_position_radius; // t9 byte0
    bool packed_position_provided; uint2 packed_position; // t9 byte16
    qcm_Hair2e3cVec3Input scene196_xyz; qcm_Hair2e3cVec4Input scene8;
    qcm_Hair2e3cQualification original_selected_probe;
};
qcm_Hair2e3cProbeInputs qcm_Hair2e3cProbeInputs_make(qcm_Hair2e3cScalarInput entity16, qcm_Hair2e3cVec4Input probe_position_radius, bool packed_position_provided, uint2 packed_position, qcm_Hair2e3cVec3Input scene196_xyz, qcm_Hair2e3cVec4Input scene8, qcm_Hair2e3cQualification original_selected_probe) { qcm_Hair2e3cProbeInputs result_struct = {entity16, probe_position_radius, packed_position_provided, packed_position, scene196_xyz, scene8, original_selected_probe}; return result_struct; }struct qcm_Hair2e3cAmbientInputs {
    qcm_Hair2e3cVec4Input entity48; qcm_Hair2e3cScalarInput scene7_x;
    qcm_Hair2e3cVec4Input t31; qcm_Hair2e3cQualification t31_native_sample;
};
qcm_Hair2e3cAmbientInputs qcm_Hair2e3cAmbientInputs_make(qcm_Hair2e3cVec4Input entity48, qcm_Hair2e3cScalarInput scene7_x, qcm_Hair2e3cVec4Input t31, qcm_Hair2e3cQualification t31_native_sample) { qcm_Hair2e3cAmbientInputs result_struct = {entity48, scene7_x, t31, t31_native_sample}; return result_struct; }struct qcm_Hair2e3cMainInputs {
    qcm_Hair2e3cScalarInput control_w; qcm_Hair2e3cVec3Input direction;
    qcm_Hair2e3cVec3Input radiance; qcm_Hair2e3cScalarInput exposure;
    qcm_Hair2e3cIntInput smoothness_mode; qcm_Hair2e3cScalarInput smoothness_multiplier;
    qcm_Hair2e3cVec3Input visibility; qcm_Hair2e3cQualification visibility_source;
    qcm_Hair2e3cVec4Input t31; qcm_Hair2e3cQualification t31_native_sample;
};
qcm_Hair2e3cMainInputs qcm_Hair2e3cMainInputs_make(qcm_Hair2e3cScalarInput control_w, qcm_Hair2e3cVec3Input direction, qcm_Hair2e3cVec3Input radiance, qcm_Hair2e3cScalarInput exposure, qcm_Hair2e3cIntInput smoothness_mode, qcm_Hair2e3cScalarInput smoothness_multiplier, qcm_Hair2e3cVec3Input visibility, qcm_Hair2e3cQualification visibility_source, qcm_Hair2e3cVec4Input t31, qcm_Hair2e3cQualification t31_native_sample) { qcm_Hair2e3cMainInputs result_struct = {control_w, direction, radiance, exposure, smoothness_mode, smoothness_multiplier, visibility, visibility_source, t31, t31_native_sample}; return result_struct; }struct qcm_Hair2e3cMainGeometry {
    uint issues; bool enabled; float3 visibility; float3 light;
    float smoothness; float lh; float nl; float nl_soft; float abs_nh;
};
qcm_Hair2e3cMainGeometry qcm_Hair2e3cMainGeometry_make(uint issues, bool enabled, float3 visibility, float3 light, float smoothness, float lh, float nl, float nl_soft, float abs_nh) { qcm_Hair2e3cMainGeometry result_struct = {issues, enabled, visibility, light, smoothness, lh, nl, nl_soft, abs_nh}; return result_struct; }bool qcm_hair_2e3c_finite(float x) { return (asuint(x) & 0x7f800000u) != 0x7f800000u; }
bool qcm_hair_2e3c_finite2(float2 x) { return qcm_hair_2e3c_finite(x.x) && qcm_hair_2e3c_finite(x.y); }
bool qcm_hair_2e3c_finite3(float3 x) { return qcm_hair_2e3c_finite2(x.xy) && qcm_hair_2e3c_finite(x.z); }
bool qcm_hair_2e3c_finite4(float4 x) { return qcm_hair_2e3c_finite3(x.xyz) && qcm_hair_2e3c_finite(x.w); }
float qcm_hair_2e3c_sat(float x) { return clamp(x, 0.0, 1.0); }
float3 qcm_hair_2e3c_sat3(float3 x) { return clamp(x, ((float3)(0.0)), ((float3)(1.0))); }
uint qcm_hair_2e3c_scalar_issues(qcm_Hair2e3cScalarInput x) {
    if (!x.provided) { return qcm_hair_2e3c_issue_missing; }
    if (!qcm_hair_2e3c_finite(x.value)) { return qcm_hair_2e3c_issue_nonfinite; }
    return 0u;
}
uint qcm_hair_2e3c_vec2_issues(qcm_Hair2e3cVec2Input x) {
    if (!x.provided) { return qcm_hair_2e3c_issue_missing; }
    if (!qcm_hair_2e3c_finite2(x.value)) { return qcm_hair_2e3c_issue_nonfinite; }
    return 0u;
}
uint qcm_hair_2e3c_vec3_issues(qcm_Hair2e3cVec3Input x) {
    if (!x.provided) { return qcm_hair_2e3c_issue_missing; }
    if (!qcm_hair_2e3c_finite3(x.value)) { return qcm_hair_2e3c_issue_nonfinite; }
    return 0u;
}
uint qcm_hair_2e3c_vec4_issues(qcm_Hair2e3cVec4Input x) {
    if (!x.provided) { return qcm_hair_2e3c_issue_missing; }
    if (!qcm_hair_2e3c_finite4(x.value)) { return qcm_hair_2e3c_issue_nonfinite; }
    return 0u;
}
uint qcm_hair_2e3c_qualification_issues(qcm_Hair2e3cQualification x) {
    if (!x.provided) { return qcm_hair_2e3c_issue_missing; }
    if (!x.qualified) { return qcm_hair_2e3c_issue_qualification; }
    return 0u;
}
qcm_Hair2e3cVec3 qcm_hair_2e3c_normalize(float3 x) {
    precise float l2 = dot(x, x);
    if (!qcm_hair_2e3c_finite3(x) || !qcm_hair_2e3c_finite(l2)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_nonfinite, ((float3)(0.0))); }
    if (l2 <= 0.0) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_normalization, ((float3)(0.0))); }
    precise float inv = rsqrt(l2);
    precise float3 value = inv * x;
    if (!qcm_hair_2e3c_finite(inv) || !qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain, ((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u, value);
}
qcm_Hair2e3cContribution qcm_hair_2e3c_contribution_failure(uint issues) { return qcm_Hair2e3cContribution_make(issues, false, ((float3)(0.0))); }
qcm_Hair2e3cLocalSurface qcm_hair_2e3c_surface_failure(uint issues) {
    return qcm_Hair2e3cLocalSurface_make(issues, ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0u);
}

// Native record/feature contract. Runtime and original view qualifications remain explicit.
// F1012..1014, F1141..1368, F1594..1735, F2029..2151, F11728..11738.
qcm_Hair2e3cMaterialQualification qcm_hair_2e3c_material_qualification(qcm_Hair2e3cProfileInputs p) {
    uint qissues = qcm_hair_2e3c_qualification_issues(p.identity) |
        qcm_hair_2e3c_qualification_issues(p.neutral_runtime_features) |
        qcm_hair_2e3c_qualification_issues(p.owner_coverage) |
        qcm_hair_2e3c_qualification_issues(p.cached_word_profile) | qcm_hair_2e3c_scalar_issues(p.prefix_g);
    if (qissues != 0u) { return qcm_Hair2e3cMaterialQualification_make(qissues, ((uint4)(0u)), ((uint4)(0u)), ((uint4)(0u)), 0.0, 0u); }
    if (!p.original_loop_count.provided || !p.raw_r8.provided || !p.raw_r85.provided ||
        !p.numeric_profile.provided || !p.raw_r86.provided || !p.raw_r88.provided || !p.raw_r89.provided || !p.instance_prefix_flags.provided ||
        !p.layer_instance_flags.provided || !p.scene24_flags.provided || !p.local_enable.provided) {
        return qcm_Hair2e3cMaterialQualification_make(qcm_hair_2e3c_issue_missing, ((uint4)(0u)), ((uint4)(0u)), ((uint4)(0u)), 0.0, 0u);
    }
    // Native Target1 uses these feature branches. The fixed UV helper below only
    // covers unit scale/atlas, zero offset/scroll/spin and unit center scale.
    // Numeric coefficients in R86/R88 and prefix G are read from this instance.
    uint flags = p.raw_r85.value.x;
    uint exec = p.raw_r85.value.y;
    bool feature_domain = (flags & 0x00000180u) == 0x00000180u &&
        (flags & 0xf026ba00u) == 0u && (exec & 0x00002000u) != 0u &&
        (exec & 0x40400340u) == 0u && (p.raw_r8.value.y & 0x00001000u) == 0u;
    bool uv_domain = p.raw_r85.value.z == 0x001e03c0u && p.raw_r85.value.w == 0u &&
        (p.raw_r86.value.x >> 16u) == 0x0101u && (p.raw_r89.value.y >> 16u) == 0u &&
        p.raw_r89.value.z == 0u && p.raw_r89.value.w == 0x3c003c00u;
    if ((p.numeric_profile.value != 1u && p.numeric_profile.value != 2u) || !feature_domain || !uv_domain ||
        p.original_loop_count.value != 1u) {
        return qcm_Hair2e3cMaterialQualification_make(qcm_hair_2e3c_issue_profile, ((uint4)(0u)), ((uint4)(0u)), ((uint4)(0u)), 0.0, 0u);
    }
    if ((p.instance_prefix_flags.value & 6u) == 6u || (p.layer_instance_flags.value & 15u) != 0u ||
        (p.scene24_flags.value & 19u) != 0u || p.local_enable.value != 0) {
        return qcm_Hair2e3cMaterialQualification_make(qcm_hair_2e3c_issue_unsupported, ((uint4)(0u)), ((uint4)(0u)), ((uint4)(0u)), 0.0, 0u);
    }
    return qcm_Hair2e3cMaterialQualification_make(0u, p.raw_r8.value, p.raw_r86.value, p.raw_r88.value, p.prefix_g.value, p.numeric_profile.value);
}

// F1594..1854 selected identity rows/scales/offsets/drifts, finite time retained.
// These 1/0 values are qualified original material branch outputs, not renderer defaults.
qcm_Hair2e3cUV qcm_hair_2e3c_ordered_uv(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cVec2Input uv, qcm_Hair2e3cScalarInput time) {
    uint issues = q.issues | qcm_hair_2e3c_vec2_issues(uv) | qcm_hair_2e3c_scalar_issues(time);
    if (issues != 0u) { return qcm_Hair2e3cUV_make(issues, ((float2)(0.0))); }
    precise float drift_x = time.value * 0.0; precise float drift_y = time.value * 0.0;
    precise float offset_x = frac(drift_x) + 0.0; precise float offset_y = frac(drift_y) + 0.0;
    precise float angle_drift = time.value * 0.0;
    precise float angle_delta = frac(angle_drift) * asfloat(0x40c90fdbu);
    precise float angle = angle_delta + 0.0; precise float sn = sin(angle); precise float cs = cos(angle); precise float neg_sn = -sn;
    precise float x0 = uv.value.x + -0.5; precise float y0 = uv.value.y + -0.5;
    precise float x1 = x0 * 1.0; precise float y1 = y0 * 1.0;
    precise float x2 = x1 + 0.5; precise float y2 = y1 + 0.5;
    precise float x3 = x2 * 1.0; precise float y3 = y2 * 1.0;
    precise float x4 = x3 * cs; precise float rx = mad(neg_sn, y3, x4);
    precise float y4 = x3 * sn; precise float ry = mad(cs, y3, y4);
    precise float2 value = float2(offset_x + rx, offset_y + ry);
    if (!qcm_hair_2e3c_finite2(value)) { return qcm_Hair2e3cUV_make(qcm_hair_2e3c_issue_numeric_domain, ((float2)(0.0))); }
    return qcm_Hair2e3cUV_make(0u, value);
}

// F511..526 and F7452..7456. Cross uses original unflipped N, not Nface.
qcm_Hair2e3cFrame qcm_hair_2e3c_frame(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cFrameInputs input) {
    uint issues = q.issues | qcm_hair_2e3c_vec3_issues(input.normal) | qcm_hair_2e3c_vec4_issues(input.tangent) | qcm_hair_2e3c_qualification_issues(input.original_varyings);
    if (issues != 0u || !input.front_face_provided) { return qcm_Hair2e3cFrame_make(issues | select(input.front_face_provided, 0u, qcm_hair_2e3c_issue_missing),0.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0))); }
    precise float sign = select(input.front_face, 1.0, -1.0);
    precise float3 nf = input.normal.value * sign;
    precise float3 n = input.normal.value; precise float3 t = input.tangent.value.xyz;
    precise float3 b = float3(n.y*t.z-n.z*t.y, n.z*t.x-n.x*t.z, n.x*t.y-n.y*t.x) * input.tangent.value.w;
    qcm_Hair2e3cVec3 ng = qcm_hair_2e3c_normalize(nf);
    if (ng.issues != 0u || !qcm_hair_2e3c_finite3(b)) { return qcm_Hair2e3cFrame_make(ng.issues | select(qcm_hair_2e3c_finite3(b), 0u, qcm_hair_2e3c_issue_numeric_domain),0.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0))); }
    return qcm_Hair2e3cFrame_make(0u,sign,nf,t,b,ng.value);
}

// F2361..2623/F3489..3553/F4500..4521/F4629..4633. No source resampling here.
qcm_Hair2e3cLocalSurface qcm_hair_2e3c_local_surface(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cFrame frame, qcm_Hair2e3cLocalInputs input) {
    uint issues = q.issues | frame.issues | qcm_hair_2e3c_vec4_issues(input.t71) | qcm_hair_2e3c_vec4_issues(input.t72) |
        qcm_hair_2e3c_vec3_issues(input.instance_tint) | qcm_hair_2e3c_qualification_issues(input.t71_native_sample) | qcm_hair_2e3c_qualification_issues(input.t72_native_sample);
    if (issues != 0u) { return qcm_hair_2e3c_surface_failure(issues); }
    precise float4 c = input.t71.value; precise float4 n = input.t72.value;
    if (any(c < ((float4)(0.0))) || any(c > ((float4)(1.0))) || any(n < ((float4)(0.0))) || any(n > ((float4)(1.0))) || any(input.instance_tint.value < ((float3)(0.0)))) { return qcm_hair_2e3c_surface_failure(qcm_hair_2e3c_issue_range); }
    precise float byte_low = asfloat(0x3b808080u); // DIFFERENT from tint byte-high 0x3b808081
    uint tintword = q.raw_r88.x;
    precise float3 tint = float3(float(tintword&255u), float((tintword>>8u)&255u), float((tintword>>16u)&255u)) * asfloat(0x3b808081u);
    precise float3 tint2 = tint*tint; precise float3 tint_delta = tint2 + ((float3)(-1.0));
    precise float3 tint_mix = 1.0*tint_delta + ((float3)(1.0)); // flags12-clear original mask1
    precise float3 local_color = tint_mix*c.xyz;
    precise float3 color = input.instance_tint.value*local_color;
    precise float s_mul = c.w*float(q.raw_r86.x&255u);
    precise float s_add = s_mul+float((q.raw_r86.x>>8u)&255u);
    precise float s = s_add*byte_low;
    precise float metal_pre = s+asfloat(0xbdcccccdu);
    precise float metal0 = qcm_hair_2e3c_sat(metal_pre);
    precise float metal = metal0*asfloat(0x3f8e38e4u);
    precise float dielectric = min(s,asfloat(0x3dcccccdu));
    precise float diffuse_gain = qcm_hair_2e3c_sat(1.0-metal);
    precise float3 cd_pre = diffuse_gain*color; precise float3 f0_mul = metal*color; precise float3 f0_pre = f0_mul+((float3)(dielectric));
    if (!qcm_hair_2e3c_finite3(color) || !qcm_hair_2e3c_finite3(cd_pre) || !qcm_hair_2e3c_finite3(f0_mul) || !qcm_hair_2e3c_finite3(f0_pre)) { return qcm_hair_2e3c_surface_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float3 cd = qcm_hair_2e3c_sat3(cd_pre); precise float3 f0 = qcm_hair_2e3c_sat3(f0_pre);
    precise float strength = float((q.raw_r86.y>>16u)&255u)*byte_low;
    precise float2 ga0 = n.yw-((float2)(0.5)); precise float2 ga1 = ga0*strength; precise float2 ga2 = ga1+((float2)(0.5));
    precise float2 ga3 = ga2*2.0+((float2)(-1.0));
    precise float lx = (ga3.x+ga3.y)*0.5; precise float ly = (ga3.x-ga3.y)*0.5;
    precise float lz = (1.0-abs(lx))-abs(ly);
    qcm_Hair2e3cVec3 decoded = qcm_hair_2e3c_normalize(float3(lx, ly, lz));
    if (decoded.issues != 0u) { return qcm_hair_2e3c_surface_failure(decoded.issues); }
    precise float rotated_x = dot(decoded.value.xy,float2(1.0, 0.0));
    precise float rotated_y = dot(decoded.value.xy,float2(0.0, 1.0));
    precise float2 local_xy = float2(rotated_x, rotated_y);
    precise float z2 = 1.0-dot(local_xy,local_xy)*asfloat(0x3f19999au);
    qcm_Hair2e3cVec3 local_n = qcm_hair_2e3c_normalize(float3(local_xy, z2));
    if (local_n.issues != 0u) { return qcm_hair_2e3c_surface_failure(local_n.issues); }
    precise float tb_multiplier = 1.0; // R8.y bit12-clear original branch
    precise float3 t = tb_multiplier*frame.tangent; precise float3 b = tb_multiplier*frame.bitangent;
    precise float3 z_nf = local_n.value.z*frame.signed_normal; precise float3 x_t = local_n.value.x*t;
    precise float3 base_n = x_t+z_nf; precise float3 y_b = local_n.value.y*b;
    qcm_Hair2e3cVec3 mapped_n = qcm_hair_2e3c_normalize(base_n+y_b);
    if (mapped_n.issues != 0u) { return qcm_hair_2e3c_surface_failure(mapped_n.issues); }
    precise float g_mul = n.x*float(q.raw_r86.y&255u);
    precise float g_add = g_mul+float((q.raw_r86.y>>8u)&255u);
    precise float local_g = g_add*byte_low; // flags30-clear SKIPS remap, F2601 -> %2012
    precise float g0 = qcm_hair_2e3c_sat(local_g);
    precise float prepared_pre = q.prefix_g*g0; precise float prepared_g = qcm_hair_2e3c_sat(prepared_pre);
    return qcm_Hair2e3cLocalSurface_make(0u,cd,f0,mapped_n.value,local_g,prepared_g,n.z,1.0,1.0,0.0,0.0,0.0,0.0,0.0,q.numeric_profile);
}

// F6750..6752/F7452..7493. Original coarse derivatives are of frame.ng.
qcm_Hair2e3cFilter qcm_hair_2e3c_filter(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFrame frame, qcm_Hair2e3cFilterInputs input) {
    uint issues = surface.issues | frame.issues | qcm_hair_2e3c_vec3_issues(input.coarse_dx_ng) | qcm_hair_2e3c_vec3_issues(input.coarse_dy_ng) | qcm_hair_2e3c_scalar_issues(input.camera9_z) | qcm_hair_2e3c_qualification_issues(input.original_coarse_semantics);
    if (issues != 0u) { return qcm_Hair2e3cFilter_make(issues,0.0,0.0); }
    precise float scale = input.camera9_z.value*asfloat(0x3eb504f3u);
    precise float3 derivative_sum = abs(input.coarse_dy_ng.value)+abs(input.coarse_dx_ng.value);
    precise float3 offset = derivative_sum*scale;
    qcm_Hair2e3cVec3 perturbed = qcm_hair_2e3c_normalize(offset+frame.ng);
    if (perturbed.issues != 0u || !qcm_hair_2e3c_finite(scale) || !qcm_hair_2e3c_finite3(derivative_sum) || !qcm_hair_2e3c_finite3(offset)) { return qcm_Hair2e3cFilter_make(perturbed.issues|qcm_hair_2e3c_issue_numeric_domain,0.0,0.0); }
    precise float c = dot(perturbed.value,frame.ng)+-1.0;
    precise float rough = max(1.0-surface.prepared_g,asfloat(0x3cf5c28fu));
    precise float rough2 = rough*rough; precise float rough4 = rough2*rough2;
    precise float correction = c*asfloat(0x3c5e5bd8u); precise float difference = rough4-correction;
    if (!qcm_hair_2e3c_finite(difference)) { return qcm_Hair2e3cFilter_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0); }
    precise float radicand = max(difference,0.0);
    if (radicand <= 0.0) { return qcm_Hair2e3cFilter_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0); }
    precise float log_r = log2(radicand); precise float log_quarter = log_r*0.25; precise float rf = exp2(log_quarter); precise float gf = 1.0-rf;
    if (!qcm_hair_2e3c_finite(rf) || !qcm_hair_2e3c_finite(gf)) { return qcm_Hair2e3cFilter_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0); }
    return qcm_Hair2e3cFilter_make(0u,rf,gf);
}

// F1015..1022/F7753..7754. Position is an explicit original reconstructed endpoint.
qcm_Hair2e3cView qcm_hair_2e3c_view(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3Input position, qcm_Hair2e3cQualification original_position) {
    uint issues = surface.issues | qcm_hair_2e3c_vec3_issues(position) | qcm_hair_2e3c_qualification_issues(original_position);
    if (issues != 0u) { return qcm_Hair2e3cView_make(issues,((float3)(0.0)),0.0,0.0); }
    qcm_Hair2e3cVec3 away = qcm_hair_2e3c_normalize(position.value);
    if (away.issues != 0u) { return qcm_Hair2e3cView_make(away.issues,((float3)(0.0)),0.0,0.0); }
    precise float nv_raw = dot(surface.normal,-away.value);
    if (!qcm_hair_2e3c_finite(nv_raw)) { return qcm_Hair2e3cView_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),0.0,0.0); }
    return qcm_Hair2e3cView_make(0u,away.value,nv_raw,qcm_hair_2e3c_sat(nv_raw));
}

// Own front producer, F527..552/F7494..7672/F7803..8096.
// Prunes only the backward/specular SSA slice. No generic ambient coefficient.
// Mode<1 selects ORIGINAL screen literals; scene724.x0 explicitly selects no correction.
qcm_Hair2e3cVec3 qcm_hair_2e3c_front_producer(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cFrame frame, qcm_Hair2e3cFrontInputs input) {
    uint issues = surface.issues | frame.issues | qcm_hair_2e3c_vec3_issues(input.selfvis0) |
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
    precise float mapped_dot = dot(sh_direction,surface.normal);
    precise float mapped_moment = sh_offset+mapped_dot;
    precise float mapped_sat = qcm_hair_2e3c_sat(mapped_moment); // %6661
    int reciprocal_exponent = 127-input.scene30_w.value;
    uint inverse_word = asuint(reciprocal_exponent)<<23u;
    precise float inverse_scale = asfloat(inverse_word);
    precise float screen_scale = inverse_scale*input.scene30_y.value;
    precise float3 selected_screen_rgb = screen_scale*((float3)(0.0)); // F7885..7887 selected original0, still evaluate scale
    if (!qcm_hair_2e3c_finite(screen_scale) || !qcm_hair_2e3c_finite3(selected_screen_rgb)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    precise float3 material_max = max(surface.cd,surface.f0);
    precise float sh_sum = final_dot+sh_scalar;
    precise float sh_sum_sat = qcm_hair_2e3c_sat(sh_sum);
    precise float3 max_delta = ((float3)(asfloat(0x3e3851ecu)))-material_max;
    precise float3 max_gain = sh_sum_sat*max_delta;
    precise float3 adjusted_max = max_gain+material_max; // %6684..6686
    precise float normal_ng = dot(surface.normal,ng);
    precise float normal_half = normal_ng*0.5; precise float normal_shift = normal_half+0.5;
    precise float normal_sat = qcm_hair_2e3c_sat(normal_shift);
    precise float negative_dot = -mapped_dot;
    precise float3 max_occl_sum = adjusted_max+((float3)(occl_min));
    precise float3 max_square = max_occl_sum*adjusted_max;
    precise float occl_offset = negative_dot-sh_offset;
    precise float occl_delta = occl_offset+normal_sat;
    precise float occl_delta_sat = qcm_hair_2e3c_sat(occl_delta);
    precise float3 material_front_term = max_square*occl_delta_sat;
    precise float normal_inv = qcm_hair_2e3c_sat(1.0-normal_sat);
    precise float3 normal_front_term = normal_inv*material_max;
    precise float3 material_front = normal_front_term+material_front_term; // %6734..6736
    precise float one_minus_occl = 1.0-occl_min;
    // The mode<3 front selected-screen contribution %6783..6785 is original0.
    precise float3 selected_screen_front = ((float3)(0.0));
    precise float highlight_dot = dot(ng,input.highlight_dir_vis.value);
    precise float highlight_sat = qcm_hair_2e3c_sat(highlight_dot);
    precise float highlight_delta = highlight_sat-highlight_dot;
    precise float3 highlight_correction = highlight_delta*ng;
    precise float3 highlight = highlight_correction+input.highlight_dir_vis.value;
    precise float highlight_inv = 1.0-highlight_sat;
    precise float mapped_highlight = max(dot(surface.normal,highlight),0.0);
    precise float lowlight = highlight_inv*mapped_sat;
    qcm_Hair2e3cVec3 highlight_normal = qcm_hair_2e3c_normalize(highlight);
    if (highlight_normal.issues != 0u) { return highlight_normal; }
    precise float highlight_sh_dot = dot(sh_vector,highlight_normal.value);
    precise float highlight_sh = highlight_sh_dot+sh_scalar;
    precise float highlight_sh_sat = qcm_hair_2e3c_sat(highlight_sh);
    precise float highlight_limit0 = highlight_inv*one_minus_occl;
    precise float highlight_limit = highlight_limit0+occl_min;
    precise float highlight_response = min(highlight_sh_sat,highlight_limit);
    precise float highlight_front_term = highlight_response*mapped_highlight;
    precise float front_response = highlight_front_term+lowlight;
    precise float3 irrad = float3(abs(input.irradz.value.x), input.irradz.value.y, input.irradz.value.z);
    precise float3 front_add = ((float3)(front_response))+material_front;
    precise float3 front_times_irrad = front_add*irrad;
    precise float3 front_before_scale = front_times_irrad+selected_screen_front;
    uint exponent_word = (asuint(input.scene30_w.value)<<23u)+1065353216u;
    precise float exponent_scale = asfloat(exponent_word);
    precise float lighting_scale = exponent_scale*input.scene30_x.value;
    precise float3 value = front_before_scale*lighting_scale; // scene724.x0 original correction bypass
    if (!qcm_hair_2e3c_finite3(sh_direction) || !qcm_hair_2e3c_finite3(material_front) || !qcm_hair_2e3c_finite3(highlight) ||
        !qcm_hair_2e3c_finite3(front_before_scale) || !qcm_hair_2e3c_finite(lighting_scale) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)));
    }
    return qcm_Hair2e3cVec3_make(0u,value);
}

// F10889..10956 own original probe decode and effective D gain. No entity/probe0 default.
qcm_Hair2e3cScalar qcm_hair_2e3c_probe_k16(qcm_Hair2e3cFrame frame, qcm_Hair2e3cVec3Input position, qcm_Hair2e3cProbeInputs input) {
    uint issues = frame.issues | qcm_hair_2e3c_vec3_issues(position) | qcm_hair_2e3c_scalar_issues(input.entity16) |
        qcm_hair_2e3c_vec4_issues(input.probe_position_radius) | qcm_hair_2e3c_vec3_issues(input.scene196_xyz) |
        qcm_hair_2e3c_vec4_issues(input.scene8) | qcm_hair_2e3c_qualification_issues(input.original_selected_probe);
    if (issues != 0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (!input.packed_position_provided) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_missing,0.0); }
    precise float radius = input.probe_position_radius.value.w;
    if (radius <= 0.0 || input.entity16.value < 0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_range,0.0); }
    uint2 packed = input.packed_position;
    uint px = packed.x&2097151u;
    uint py_low = packed.x>>21u; uint py_hi = (packed.y<<11u)&2095104u; uint py = py_hi|py_low;
    uint pz = (packed.y>>10u)&2097151u;
    precise float3 fractions = float3(float(px), float(py), float(pz))/2097151.0;
    precise float3 fractions2 = fractions*2.0; precise float3 decoded = fractions2+((float3)(-1.0));
    precise float3 local = radius*decoded;
    precise float3 world = input.probe_position_radius.value.xyz+local;
    precise float3 relative = world-input.scene196_xyz.value;
    precise float3 delta = relative-position.value;
    precise float x2 = delta.x*delta.x; precise float y2 = delta.y*delta.y; precise float xy2 = y2+x2; precise float z2 = delta.z*delta.z; precise float d2 = xy2+z2;
    precise float twice_radius = radius*2.0;
    if (!qcm_hair_2e3c_finite3(world) || !qcm_hair_2e3c_finite3(delta) || !qcm_hair_2e3c_finite(d2) || !qcm_hair_2e3c_finite(twice_radius) || twice_radius == 0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float distance = sqrt(d2); precise float distance_ratio = distance/twice_radius;
    precise float falloff_pre = 1.0-distance_ratio; precise float falloff = qcm_hair_2e3c_sat(falloff_pre);
    precise float gain_mul = input.scene8.value.x*falloff; precise float gain_pre = gain_mul+input.scene8.value.y;
    precise float vertical_dot = dot(float3(0.0, 0.0, 1.0),frame.ng);
    precise float vertical_mul = vertical_dot*input.scene8.value.z; precise float vertical_pre = vertical_mul+input.scene8.value.w;
    if (!qcm_hair_2e3c_finite(gain_pre) || !qcm_hair_2e3c_finite(vertical_pre)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float gain = qcm_hair_2e3c_sat(gain_pre); precise float vertical = qcm_hair_2e3c_sat(vertical_pre);
    precise float factor = vertical*gain; precise float value = factor*input.entity16.value;
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

// Own 2e3c fixed5 final-word shortcut; proof manifest 8f6b38e86775c8c22eb931de3d34f24cea99364703275b0df8366f909ed8c417.
// Preserve the original caller qualifications before entering this word leaf.
// This exposes only F2I/reinterpret/SAT output, not an alternative FFMA word.
// Coefficient5 and bias-K only: K=4261169664, all raw uint words are covered
// under the current cached primitive contract. Dynamic C/B and other powers
// are excluded; this is not preceding-F32 or original-GPU equivalence.
uint qcm_hair_2e3c_power5_terminal_word(uint input_word) {
    if ((input_word & 0x80000000u) != 0u) {
        // Negative signed input gives T<=-K: original INTMIN then SAT +0.
        return 0u;
    }
    uint q = qcm_cached_i2fp_quantized_magnitude(input_word);
    if (q < 852233933u || q > 1281730662u) {
        // Below L: negative T. Above H: positive F2I INTMAX/NaN/SAT +0.
        // The first I2FP carry to2^31 is also above H.
        return 0u;
    }
    // uint modulo2^32 cancels the product wrap: exact 1<=T<=2^31-2.
    uint exact_value_word = 5u*q-4261169664u;
    // RN_F32(T), preserving the second RN separately from the first I2FP.
    uint rounded_integer = qcm_cached_i2fp_quantized_magnitude(exact_value_word);
    // Positive RN carry to2^31 must become original F2I INTMAX, not -0.
    uint converted_word = select(rounded_integer >= 0x80000000u, 0x7fffffffu, rounded_integer);
    return qcm_cached_add_zero_ftz_sat_word(converted_word);
}

// F11049..11053/F11314..11332: raw signed word->float, coeff5, bias, fptosi, bitcast, SAT.
// Exact fixed primitive reuse ONLY. Profile1 retains source-domain rejection;
// profile2 explicitly selects the own original SM120 cached static-inference contract.
qcm_Hair2e3cScalar qcm_hair_2e3c_cached5(float x, uint numeric_profile) {
    if (!qcm_hair_2e3c_finite(x)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_nonfinite,0.0); }
    if (numeric_profile != 1u && numeric_profile != 2u) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0); }
    if (numeric_profile == 1u) {
        // Historical bounded source-DXIL preview domain, unchanged.
        precise float as_float_integer = float(asint(x));
        precise float multiply = as_float_integer*5.0;
        precise float converted_operand = multiply+asfloat(0xcf7dfc4au);
        if (!qcm_hair_2e3c_finite(converted_operand) || converted_operand < -2147483648.0 || converted_operand >= 2147483648.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_integer_domain,0.0); }
    }
    // Profile2 preserves own original signed-word/I2FP RN/FFMA FTZ/F2I
    // inferred primitive/bitcast/SAT. No input clamp, WGSL numeric cast,
    // altered NL/Nv or amount/override cancellation supplies the result.
    precise float value = asfloat(qcm_hair_2e3c_power5_terminal_word(asuint(x)));
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

// F8115..8127. Caller samples native t31/s3 LOD0 using this exact UV.
qcm_Hair2e3cUV qcm_hair_2e3c_ambient_lut_uv(qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface) {
    uint issues = view.issues|filtered_surface.issues;
    if (issues != 0u) { return qcm_Hair2e3cUV_make(issues,((float2)(0.0))); }
    precise float2 coordinate = float2(view.nv, filtered_surface.smoothness)*0.984375+((float2)(0.0078125));
    if (!qcm_hair_2e3c_finite2(coordinate)) { return qcm_Hair2e3cUV_make(qcm_hair_2e3c_issue_numeric_domain,((float2)(0.0))); }
    return qcm_Hair2e3cUV_make(0u,coordinate);
}

// F8128..8168/F11641..11647. Qualified film0: B*F0 + A, ordered maxR(maxG,B).
qcm_Hair2e3cScalar qcm_hair_2e3c_energy_remainder(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec4Input t31, qcm_Hair2e3cQualification qualified_sample) {
    uint issues = surface.issues|qcm_hair_2e3c_vec4_issues(t31)|qcm_hair_2e3c_qualification_issues(qualified_sample);
    if (issues != 0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (surface.film != 0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_unsupported,0.0); }
    precise float3 energy_mul = t31.value.z*surface.f0; precise float3 energy = energy_mul+((float3)(t31.value.w));
    if (!qcm_hair_2e3c_finite3(energy_mul) || !qcm_hair_2e3c_finite3(energy)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float gb = max(energy.y,energy.z); precise float rgb = max(energy.x,gb); precise float remainder = 1.0-rgb;
    return qcm_Hair2e3cScalar_make(0u,remainder);
}

// F11030..11063. Own scalar only; does not invoke full skin ambient/back kernel.
qcm_Hair2e3cScalar qcm_hair_2e3c_ambient_micro(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface) {
    uint issues = surface.issues|view.issues|filtered_surface.issues;
    if (issues != 0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    precise float r = filtered_surface.roughness;
    precise float b0 = view.nv*0.5; precise float b = b0+0.5; precise float r2 = r*r;
    int qword = (asint(b)>>1u)+532487669; precise float q = asfloat(qword);
    precise float width_a = 1.25-r*asfloat(0x3fcccccdu);
    precise float width_b = asfloat(0x3f0ccccdu)-r*asfloat(0x3e4ccccdu);
    precise float width = max(width_b,width_a);
    precise float four_r2 = r2*4.0; precise float cap_r2 = min(four_r2,1.0);
    precise float peak_add = cap_r2+q; precise float peak_mul = peak_add*width;
    precise float denominator = q+asfloat(0x3ccccccdu);
    if (denominator == 0.0 || !qcm_hair_2e3c_finite(denominator) || !qcm_hair_2e3c_finite(peak_mul) || !qcm_hair_2e3c_finite(four_r2)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float peak_div = peak_mul/denominator; precise float peak = peak_div*b;
    qcm_Hair2e3cScalar fraction = qcm_hair_2e3c_cached5(1.0-view.nv, surface.numeric_profile);
    if (fraction.issues != 0u) { return fraction; }
    precise float base = (1.0-fraction.value)*asfloat(0x3f866666u);
    precise float delta = (peak-base)*r; precise float tail = r2*asfloat(0x3ec28f5cu);
    precise float base_tail = base+tail; precise float micro_base = base_tail+delta;
    precise float override_term = (1.0-micro_base)*surface.micro_override; precise float value = override_term+micro_base;
    if (!qcm_hair_2e3c_finite(q) || !qcm_hair_2e3c_finite(peak) || !qcm_hair_2e3c_finite(delta) || !qcm_hair_2e3c_finite(micro_base) || !qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

// F11112..11121/F11648..11660. Exact coat exponent0 gives same coeff5/bias as cached5.
// Keep evaluated kernel and multiply original hAmount0; do not infer aux0.
qcm_Hair2e3cScalar qcm_hair_2e3c_coat(qcm_Hair2e3cLocalSurface surface, float cosine) {
    if (surface.issues != 0u) { return qcm_Hair2e3cScalar_make(surface.issues,0.0); }
    if (surface.coat_exponent != 0.0 || surface.coat_amount != 0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_unsupported,0.0); }
    precise float coefficient = 5.0-surface.coat_exponent*4.0;
    precise float bias_mul = surface.coat_exponent*asfloat(0x4f7dfc4au);
    precise float bias = bias_mul+asfloat(0xcf7dfc4au);
    if (coefficient != 5.0 || asuint(bias) != 0xcf7dfc4au) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_unsupported,0.0); }
    qcm_Hair2e3cScalar fresnel = qcm_hair_2e3c_cached5(1.0-cosine, surface.numeric_profile);
    if (fresnel.issues != 0u) { return fresnel; }
    precise float value = fresnel.value*surface.coat_amount;
    return qcm_Hair2e3cScalar_make(0u,value);
}

// F8104..8108/F11077..11102/F11128..11171. No ambient cap or back transmission.
qcm_Hair2e3cContribution qcm_hair_2e3c_ambient(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cVec3 front, qcm_Hair2e3cScalar k16, qcm_Hair2e3cAmbientInputs input) {
    uint prerequisite_issues = q.issues|surface.issues|view.issues|filtered_surface.issues;
    if (prerequisite_issues != 0u) { return qcm_hair_2e3c_contribution_failure(prerequisite_issues); }
    if ((q.raw_r8.z&1048576u) != 0u) { return qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))); }
    uint issues = front.issues|k16.issues|qcm_hair_2e3c_vec4_issues(input.entity48)|qcm_hair_2e3c_scalar_issues(input.scene7_x);
    if (issues != 0u) { return qcm_hair_2e3c_contribution_failure(issues); }
    qcm_Hair2e3cScalar remainder = qcm_hair_2e3c_energy_remainder(surface,input.t31,input.t31_native_sample);
    qcm_Hair2e3cScalar micro = qcm_hair_2e3c_ambient_micro(surface,view,filtered_surface);
    qcm_Hair2e3cScalar coat = qcm_hair_2e3c_coat(surface,view.nv);
    uint kernel_issues = remainder.issues|micro.issues|coat.issues;
    if (kernel_issues != 0u) { return qcm_hair_2e3c_contribution_failure(kernel_issues); }
    if (surface.extra != 0.0) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_unsupported); }
    precise float3 entity_delta = input.entity48.value.xyz+((float3)(-1.0));
    precise float3 entity_product = entity_delta*input.entity48.value.w;
    precise float3 occl_d = entity_product+((float3)(1.0));
    precise float k_plus_one = k16.value+1.0; precise float3 scaled = k_plus_one*occl_d;
    precise float3 scaled_inv = ((float3)(1.0))-scaled;
    precise float3 correction_mul = input.scene7_x.value*scaled_inv; precise float3 correction = correction_mul+scaled;
    precise float add_scale = input.scene7_x.value*k16.value; precise float3 add = add_scale*occl_d;
    precise float one_minus_coat = 1.0-coat.value; precise float remaining_coat = one_minus_coat*remainder.value;
    precise float3 response_mul = micro.value*correction; precise float3 response = ((float3)(surface.extra))+response_mul;
    precise float3 lit = response*front.value; precise float3 weighted = lit*remaining_coat;
    precise float3 with_add = weighted+add; precise float3 value = with_add*surface.coverage;
    if (!qcm_hair_2e3c_finite3(entity_product) || !qcm_hair_2e3c_finite3(scaled) || !qcm_hair_2e3c_finite3(correction_mul) ||
        !qcm_hair_2e3c_finite3(correction) || !qcm_hair_2e3c_finite3(add) || !qcm_hair_2e3c_finite3(lit) ||
        !qcm_hair_2e3c_finite3(weighted) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain);
    }
    return qcm_Hair2e3cContribution_make(0u,true,value);
}

qcm_Hair2e3cMainGeometry qcm_hair_2e3c_main_geometry_failure(uint issues) {
    return qcm_Hair2e3cMainGeometry_make(issues,false,((float3)(0.0)),((float3)(0.0)),0.0,0.0,0.0,0.0,0.0);
}

// F11182..11298. Keep original control/material/visibility gates; direction unnormalized.
// A caller visibility endpoint is original-semantic acquisition, never inferred from final RGB.
qcm_Hair2e3cMainGeometry qcm_hair_2e3c_main_geometry(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cMainInputs input) {
    uint issues = q.issues|surface.issues|view.issues|filtered_surface.issues|qcm_hair_2e3c_scalar_issues(input.control_w);
    if (issues != 0u) { return qcm_hair_2e3c_main_geometry_failure(issues); }
    if (input.control_w.value < -1.0) { return qcm_hair_2e3c_main_geometry_failure(0u); }
    if ((q.raw_r8.y&262144u) != 0u) { return qcm_hair_2e3c_main_geometry_failure(0u); }
    uint active_issues = qcm_hair_2e3c_vec3_issues(input.direction)|qcm_hair_2e3c_vec3_issues(input.radiance)|qcm_hair_2e3c_scalar_issues(input.exposure);
    if (active_issues != 0u) { return qcm_hair_2e3c_main_geometry_failure(active_issues); }
    if (!input.smoothness_mode.provided) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_missing); }
    if (input.exposure.value < 0.0 || any(input.radiance.value < ((float3)(0.0)))) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_range); }
    precise float3 light = input.exposure.value*input.radiance.value; // %9660..9662
    if (!qcm_hair_2e3c_finite3(light)) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float multiplier = 1.0; // ORIGINAL scene85.mode2 branch literal1
    if (input.smoothness_mode.value != 2) {
        uint multiplier_issues = qcm_hair_2e3c_scalar_issues(input.smoothness_multiplier);
        if (multiplier_issues != 0u) { return qcm_hair_2e3c_main_geometry_failure(multiplier_issues); }
        multiplier = input.smoothness_multiplier.value;
    }
    precise float3 visibility = ((float3)(1.0)); // ORIGINAL control<0 branch literal1
    if (input.control_w.value >= 0.0) {
        uint visibility_issues = qcm_hair_2e3c_vec3_issues(input.visibility)|qcm_hair_2e3c_qualification_issues(input.visibility_source);
        if (visibility_issues != 0u) { return qcm_hair_2e3c_main_geometry_failure(visibility_issues); }
        if (any(input.visibility.value < ((float3)(0.0))) || any(input.visibility.value > ((float3)(1.0)))) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_range); }
        visibility = input.visibility.value;
    }
    precise float min_yz = min(visibility.y,visibility.z); precise float min_rgb = min(visibility.x,min_yz);
    // Correct F11271 literal: 0x3F10000000000000 -> F32 0x38800000 -> 2^-14.
    if (min_rgb < asfloat(0x38800000u)) { return qcm_hair_2e3c_main_geometry_failure(0u); }
    precise float gm = multiplier*filtered_surface.smoothness;
    precise float3 half_source = input.direction.value-view.away;
    qcm_Hair2e3cVec3 half_vector = qcm_hair_2e3c_normalize(half_source);
    if (half_vector.issues != 0u) { return qcm_hair_2e3c_main_geometry_failure(half_vector.issues); }
    precise float lh = dot(-view.away,half_vector.value);
    precise float nl = dot(input.direction.value,surface.normal); // RAW %9725
    precise float ns = qcm_hair_2e3c_sat(nl);
    precise float occ_inv = 1.0-surface.occlusion;
    int occ_word = asint(occ_inv);
    // Source sub nsw int. Exact bound rejects overflow, no epsilon/reciprocal substitute.
    if (occ_word < -17624637) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_integer_domain); }
    precise float reciprocal_o = asfloat(2129859010u-asuint(occ_inv));
    precise float ns2 = ns*ns; precise float nl_pre = ns2*reciprocal_o;
    if (!qcm_hair_2e3c_finite(nl_pre) || !qcm_hair_2e3c_finite(gm) || !qcm_hair_2e3c_finite(nl) || !qcm_hair_2e3c_finite(lh)) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float nl_sat = qcm_hair_2e3c_sat(nl_pre); precise float nl_soft = nl_sat*ns;
    precise float nh = dot(surface.normal,half_vector.value); precise float abs_nh = abs(nh);
    if (!qcm_hair_2e3c_finite(abs_nh)) { return qcm_hair_2e3c_main_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
    return qcm_Hair2e3cMainGeometry_make(0u,true,visibility,light,gm,lh,nl,nl_soft,abs_nh);
}

// F11601..11605: SIGNED original NL and own gm. No SAT or view-UV substitution.
qcm_Hair2e3cUV qcm_hair_2e3c_main_lut_uv(qcm_Hair2e3cMainGeometry geometry) {
    if (geometry.issues != 0u) { return qcm_Hair2e3cUV_make(geometry.issues,((float2)(0.0))); }
    if (!geometry.enabled) { return qcm_Hair2e3cUV_make(qcm_hair_2e3c_issue_unsupported,((float2)(0.0))); }
    precise float2 coordinate = float2(geometry.nl, geometry.smoothness)*0.984375+((float2)(0.0078125));
    if (!qcm_hair_2e3c_finite2(coordinate)) { return qcm_Hair2e3cUV_make(qcm_hair_2e3c_issue_numeric_domain,((float2)(0.0))); }
    return qcm_Hair2e3cUV_make(0u,coordinate);
}

// F11299..11341: Own main forward micro. No full f323/f586 wrapper.
qcm_Hair2e3cScalar qcm_hair_2e3c_main_micro(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry geometry) {
    uint issues = surface.issues|view.issues|geometry.issues;
    if (issues != 0u) { return qcm_Hair2e3cScalar_make(issues,0.0); }
    if (!geometry.enabled) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_unsupported,0.0); }
    precise float r = 1.0-geometry.smoothness; precise float r2 = r*r;
    precise float width_a = 1.25-r*asfloat(0x3fcccccdu);
    precise float width_b = asfloat(0x3f0ccccdu)-r*asfloat(0x3e4ccccdu);
    precise float width = max(width_b,width_a);
    precise float four_r2 = r2*4.0; precise float capped_r2 = min(four_r2,1.0);
    precise float peak_add = capped_r2+geometry.abs_nh; precise float peak_mul = peak_add*width;
    precise float denominator = geometry.abs_nh+asfloat(0x3ccccccdu);
    if (!qcm_hair_2e3c_finite(four_r2) || !qcm_hair_2e3c_finite(peak_mul) || !qcm_hair_2e3c_finite(denominator) || denominator == 0.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float peak_div = peak_mul/denominator; precise float lh2 = geometry.lh*geometry.lh; precise float peak = lh2*peak_div;
    qcm_Hair2e3cScalar fraction_l = qcm_hair_2e3c_cached5(1.0-geometry.nl, surface.numeric_profile);
    precise float abs_nv = abs(view.nv_raw);
    qcm_Hair2e3cScalar fraction_v = qcm_hair_2e3c_cached5(asfloat(0x3f7fff58u)-abs_nv, surface.numeric_profile);
    uint cached_issues = fraction_l.issues|fraction_v.issues;
    if (cached_issues != 0u) { return qcm_Hair2e3cScalar_make(cached_issues,0.0); }
    precise float base_l = (1.0-fraction_l.value)*asfloat(0x3f866666u);
    precise float base = base_l*(1.0-fraction_v.value);
    precise float delta = (peak-base)*r; precise float tail = r2*asfloat(0x3ec28f5cu);
    precise float base_tail = base+tail; precise float micro_base = base_tail+delta;
    precise float override_term = (1.0-micro_base)*surface.micro_override; precise float value = override_term+micro_base;
    if (!qcm_hair_2e3c_finite(peak) || !qcm_hair_2e3c_finite(delta) || !qcm_hair_2e3c_finite(micro_base) || !qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

// F11641..11711. Per-light FMin32255 before original coverage, returned separately
// so incoming helper can keep original mainD + ambientD operand order.
struct qcm_Hair2e3cSharedMainCoat { bool executed; qcm_Hair2e3cScalar result; };
qcm_Hair2e3cSharedMainCoat qcm_Hair2e3cSharedMainCoat_make(bool executed, qcm_Hair2e3cScalar result) { qcm_Hair2e3cSharedMainCoat result_struct = {executed, result}; return result_struct; }struct qcm_Hair2e3cMainWithCoat { qcm_Hair2e3cContribution contribution; qcm_Hair2e3cSharedMainCoat coat; };
qcm_Hair2e3cMainWithCoat qcm_Hair2e3cMainWithCoat_make(qcm_Hair2e3cContribution contribution, qcm_Hair2e3cSharedMainCoat coat) { qcm_Hair2e3cMainWithCoat result_struct = {contribution, coat}; return result_struct; }qcm_Hair2e3cMainWithCoat qcm_hair_2e3c_main_with_coat(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry geometry, qcm_Hair2e3cMainInputs input) {
    uint issues = surface.issues|view.issues|geometry.issues;
    if (issues != 0u) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(issues), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    if (!geometry.enabled) { return qcm_Hair2e3cMainWithCoat_make(qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    if (surface.extra != 0.0) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_unsupported), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    qcm_Hair2e3cScalar micro = qcm_hair_2e3c_main_micro(surface,view,geometry);
    qcm_Hair2e3cScalar energy = qcm_hair_2e3c_energy_remainder(surface,input.t31,input.t31_native_sample);
    qcm_Hair2e3cScalar coat = qcm_hair_2e3c_coat(surface,geometry.lh);
    qcm_Hair2e3cSharedMainCoat shared_coat = qcm_Hair2e3cSharedMainCoat_make(true,coat);
    uint kernel_issues = micro.issues|energy.issues|coat.issues;
    if (kernel_issues != 0u) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(kernel_issues),shared_coat); }
    precise float3 lit = geometry.light*geometry.visibility;
    precise float one_minus_coat = 1.0-coat.value;
    precise float weight0 = energy.value*geometry.nl_soft; precise float weight = weight0*one_minus_coat;
    precise float3 micro_light = micro.value*lit; precise float3 weighted = micro_light*weight;
    if (!qcm_hair_2e3c_finite3(lit) || !qcm_hair_2e3c_finite(weight) || !qcm_hair_2e3c_finite3(micro_light) || !qcm_hair_2e3c_finite3(weighted)) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain),shared_coat); }
    precise float3 capped = min(weighted,((float3)(32255.0))); precise float3 value = capped*surface.coverage;
    return qcm_Hair2e3cMainWithCoat_make(qcm_Hair2e3cContribution_make(0u,true,value),shared_coat);
}

// Preserve the existing independent-D public result ABI.
qcm_Hair2e3cContribution qcm_hair_2e3c_main(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry geometry, qcm_Hair2e3cMainInputs input) {
    qcm_Hair2e3cMainWithCoat main_bundle = qcm_hair_2e3c_main_with_coat(surface,view,geometry,input);
    return main_bundle.contribution;
}

// F11709..11738/F12989..12991. Only explicit qualified local-enable0 is accepted.
// Disabled main takes original ambient phi directly, not a synthetic local0 add.
qcm_Hair2e3cVec3 qcm_hair_2e3c_incoming(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cContribution ambient, qcm_Hair2e3cContribution main) {
    uint issues = q.issues|ambient.issues|main.issues;
    if (issues != 0u) { return qcm_Hair2e3cVec3_make(issues,((float3)(0.0))); }
    if (!main.enabled) { return qcm_Hair2e3cVec3_make(0u,ambient.value); }
    precise float3 value = main.value+ambient.value;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cVec3_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0))); }
    return qcm_Hair2e3cVec3_make(0u,value);
}

// F12992..13004/F13074..13117. Original ordinary independent Target1, alpha0.
// Chosen unsigned-transport domain rejects negative D; original has no lower clamp.
qcm_Hair2e3cTarget1 qcm_hair_2e3c_terminal(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3 incoming, qcm_Hair2e3cScalarInput entity_scale) {
    uint issues = surface.issues|incoming.issues|qcm_hair_2e3c_scalar_issues(entity_scale);
    if (issues != 0u) { return qcm_Hair2e3cTarget1_make(issues,((float4)(0.0))); }
    if (entity_scale.value < 0.0 || any(surface.cd < ((float3)(0.0)))) { return qcm_Hair2e3cTarget1_make(qcm_hair_2e3c_issue_range,((float4)(0.0))); }
    precise float3 scaled = entity_scale.value*incoming.value;
    precise float3 sqrt_cd = sqrt(surface.cd);
    precise float r = scaled.x*sqrt_cd.x; precise float g = scaled.y*sqrt_cd.y; precise float b = sqrt_cd.z*scaled.z;
    precise float3 before_cap = float3(r, g, b);
    if (!qcm_hair_2e3c_finite3(scaled) || !qcm_hair_2e3c_finite3(before_cap)) { return qcm_Hair2e3cTarget1_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0))); }
    precise float3 capped = min(before_cap,((float3)(32255.0)));
    precise float3 marked = select(surface.mark >= 1.0, ((float3)(0.0)), capped);
    if (any(marked < ((float3)(0.0)))) { return qcm_Hair2e3cTarget1_make(qcm_hair_2e3c_issue_range,((float4)(0.0))); }
    return qcm_Hair2e3cTarget1_make(0u,float4(marked, 0.0));
}