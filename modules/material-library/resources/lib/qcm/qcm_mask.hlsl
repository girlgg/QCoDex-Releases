// Pure exact-m9 ace2 mask candidate; no resources, entry points or renderer defaults.
// PS DXBC ace2a9a0e3b2f0347e6bf32ad3e4386a0c7b4e1950b771e66ef77dd0aa1bbe30.
// F references are one-based lines of the copied complete original dxc text.
// eeee preVS COLOR0 is one scalar packed in register3.z, not common COLOR.x.
// Caller establishes complete GameIdentity, exact PS/VS/material/layout/native views,
// original center interpolation, neutral dynamic fade and actual source endpoints.
// provided permits actual input or an explicit authored ORIGINAL semantic endpoint;
// it does not make missing/uncaptured native runtime values neutral.
// Every result requires valid && issues==0. Failure payload fields are uncomputed,
// never coverage0, hidden geometry, a native clear/default or accepted SSS diffuse.
// Original zero coverage is a successful discard result, separately represented.
// Structs are immutable constructor results; no mutable local aggregate/const array.
// Source arithmetic groups are retained. Backend fast math/rounding is unverified.

static const uint qcm_mask_issue_missing = 1u;
static const uint qcm_mask_issue_qualification = 2u;
static const uint qcm_mask_issue_nonfinite = 4u;
static const uint qcm_mask_issue_integer_domain = 8u;
static const uint qcm_mask_issue_numeric_domain = 16u;
static const uint qcm_mask_issue_range = 32u;
static const uint qcm_mask_issue_profile = 64u;

struct qcm_mask_BoolInput { bool provided; bool value; };
qcm_mask_BoolInput qcm_mask_BoolInput_make(bool provided, bool value) { qcm_mask_BoolInput result_struct = {provided, value}; return result_struct; }struct qcm_mask_ScalarInput { bool provided; float value; };
qcm_mask_ScalarInput qcm_mask_ScalarInput_make(bool provided, float value) { qcm_mask_ScalarInput result_struct = {provided, value}; return result_struct; }struct qcm_mask_Vec2Input { bool provided; float2 value; };
qcm_mask_Vec2Input qcm_mask_Vec2Input_make(bool provided, float2 value) { qcm_mask_Vec2Input result_struct = {provided, value}; return result_struct; }struct qcm_mask_Vec3Input { bool provided; float3 value; };
qcm_mask_Vec3Input qcm_mask_Vec3Input_make(bool provided, float3 value) { qcm_mask_Vec3Input result_struct = {provided, value}; return result_struct; }struct qcm_mask_Vec4Input { bool provided; float4 value; };
qcm_mask_Vec4Input qcm_mask_Vec4Input_make(bool provided, float4 value) { qcm_mask_Vec4Input result_struct = {provided, value}; return result_struct; }struct qcm_mask_WordsInput { bool provided; uint4 value; };
qcm_mask_WordsInput qcm_mask_WordsInput_make(bool provided, uint4 value) { qcm_mask_WordsInput result_struct = {provided, value}; return result_struct; }struct qcm_mask_U32Input { bool provided; uint value; };
qcm_mask_U32Input qcm_mask_U32Input_make(bool provided, uint value) { qcm_mask_U32Input result_struct = {provided, value}; return result_struct; }struct qcm_mask_ProfileInputs {
    qcm_mask_BoolInput exact_m9_identity;
    qcm_mask_BoolInput original_center_interpolation;
    qcm_mask_BoolInput neutral_dynamic_fade;
    qcm_mask_WordsInput r8;
    qcm_mask_WordsInput r85;
    qcm_mask_WordsInput r86;
    qcm_mask_WordsInput r89;
};
qcm_mask_ProfileInputs qcm_mask_ProfileInputs_make(qcm_mask_BoolInput exact_m9_identity, qcm_mask_BoolInput original_center_interpolation, qcm_mask_BoolInput neutral_dynamic_fade, qcm_mask_WordsInput r8, qcm_mask_WordsInput r85, qcm_mask_WordsInput r86, qcm_mask_WordsInput r89) { qcm_mask_ProfileInputs result_struct = {exact_m9_identity, original_center_interpolation, neutral_dynamic_fade, r8, r85, r86, r89}; return result_struct; }struct qcm_mask_Profile { uint issues; bool valid; };
qcm_mask_Profile qcm_mask_Profile_make(uint issues, bool valid) { qcm_mask_Profile result_struct = {issues, valid}; return result_struct; }struct qcm_mask_UV { uint issues; bool valid; float2 value; };
qcm_mask_UV qcm_mask_UV_make(uint issues, bool valid, float2 value) { qcm_mask_UV result_struct = {issues, valid, value}; return result_struct; }struct qcm_mask_Address {
    uint issues; bool valid;
    float2 screen_before_truncation; int phase_i32;
    int2 noise_texel_i32; float2 gather_uv;
    uint layer_u32; float threshold_gate;
};
qcm_mask_Address qcm_mask_Address_make(uint issues, bool valid, float2 screen_before_truncation, int phase_i32, int2 noise_texel_i32, float2 gather_uv, uint layer_u32, float threshold_gate) { qcm_mask_Address result_struct = {issues, valid, screen_before_truncation, phase_i32, noise_texel_i32, gather_uv, layer_u32, threshold_gate}; return result_struct; }struct qcm_mask_Taps {
    uint issues; bool valid;
    float2 uv0; float2 uv1; float2 uv2; float2 uv3;
};
qcm_mask_Taps qcm_mask_Taps_make(uint issues, bool valid, float2 uv0, float2 uv1, float2 uv2, float2 uv3) { qcm_mask_Taps result_struct = {issues, valid, uv0, uv1, uv2, uv3}; return result_struct; }struct qcm_mask_Thresholds { uint issues; bool valid; float4 value; };
qcm_mask_Thresholds qcm_mask_Thresholds_make(uint issues, bool valid, float4 value) { qcm_mask_Thresholds result_struct = {issues, valid, value}; return result_struct; }struct qcm_mask_Result {
    uint issues; bool valid; uint coverage;
    float minimum; uint minimum_metadata_bit; bool zero_coverage_discard;
};
qcm_mask_Result qcm_mask_Result_make(uint issues, bool valid, uint coverage, float minimum, uint minimum_metadata_bit, bool zero_coverage_discard) { qcm_mask_Result result_struct = {issues, valid, coverage, minimum, minimum_metadata_bit, zero_coverage_discard}; return result_struct; }struct qcm_mask_Metadata { uint issues; bool valid; bool written; uint value; };
qcm_mask_Metadata qcm_mask_Metadata_make(uint issues, bool valid, bool written, uint value) { qcm_mask_Metadata result_struct = {issues, valid, written, value}; return result_struct; }bool qcm_mask_finite(float value) {
    return value == value && abs(value) <= asfloat(0x7f7fffffu);
}
bool qcm_mask_finite2(float2 value) {
    return qcm_mask_finite(value.x) && qcm_mask_finite(value.y);
}
bool qcm_mask_finite3(float3 value) {
    return qcm_mask_finite(value.x) && qcm_mask_finite(value.y) && qcm_mask_finite(value.z);
}
bool qcm_mask_finite4(float4 value) {
    return qcm_mask_finite(value.x) && qcm_mask_finite(value.y) &&
        qcm_mask_finite(value.z) && qcm_mask_finite(value.w);
}
uint qcm_mask_qualification_issues(qcm_mask_BoolInput input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!input.value) { return qcm_mask_issue_qualification; }
    return 0u;
}
uint qcm_mask_scalar_issues(qcm_mask_ScalarInput input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!qcm_mask_finite(input.value)) { return qcm_mask_issue_nonfinite; }
    return 0u;
}
uint qcm_mask_vec2_issues(qcm_mask_Vec2Input input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!qcm_mask_finite2(input.value)) { return qcm_mask_issue_nonfinite; }
    return 0u;
}
uint qcm_mask_vec3_issues(qcm_mask_Vec3Input input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!qcm_mask_finite3(input.value)) { return qcm_mask_issue_nonfinite; }
    return 0u;
}
uint qcm_mask_vec4_issues(qcm_mask_Vec4Input input) {
    if (!input.provided) { return qcm_mask_issue_missing; }
    if (!qcm_mask_finite4(input.value)) { return qcm_mask_issue_nonfinite; }
    return 0u;
}
bool qcm_mask_i32_domain(float value) {
    // Checked finite source domain before fptosi; no clamp/saturation fallback.
    return qcm_mask_finite(value) && value >= asfloat(0xcf000000u) &&
        value < asfloat(0x4f000000u);
}
bool qcm_mask_u32_domain(float value) {
    // Explicit nonnegative finite source qualification before fptoui.
    return qcm_mask_finite(value) && value >= 0.0 && value < asfloat(0x4f800000u);
}
qcm_mask_UV qcm_mask_uv_failure(uint issues) {
    return qcm_mask_UV_make(issues, false, ((float2)(0.0)));
}
qcm_mask_Address qcm_mask_address_failure(uint issues) {
    return qcm_mask_Address_make(issues, false, ((float2)(0.0)), 0,
        ((int2)(0)), ((float2)(0.0)), 0u, 0.0);
}
qcm_mask_Taps qcm_mask_taps_failure(uint issues) {
    return qcm_mask_Taps_make(issues, false, ((float2)(0.0)), ((float2)(0.0)),
        ((float2)(0.0)), ((float2)(0.0)));
}
qcm_mask_Result qcm_mask_result_failure(uint issues) {
    return qcm_mask_Result_make(issues, false, 0u, 0.0, 0u, false);
}

// Native ACE2 mask input contract,
// Caller identity qualification verifies native shader and record facts,
// eeee preVS/ace2 PS, actual COLOR locator policy and source interpolation.
// No raw bit is cleared; this is independent from the existing four D profiles.
qcm_mask_Profile qcm_mask_m9_profile(qcm_mask_ProfileInputs input) {
    uint issues = qcm_mask_qualification_issues(input.exact_m9_identity) |
        qcm_mask_qualification_issues(input.original_center_interpolation) |
        qcm_mask_qualification_issues(input.neutral_dynamic_fade);
    if (issues != 0u) { return qcm_mask_Profile_make(issues, false); }
    if (!input.r8.provided || !input.r85.provided || !input.r86.provided || !input.r89.provided) {
        return qcm_mask_Profile_make(qcm_mask_issue_missing, false);
    }
    uint selector = (input.r85.value.x >> 4u) & 7u;
    bool uv_domain = (input.r86.value.x >> 16u) == 0x0101u &&
        (input.r89.value.y >> 16u) == 0u && input.r89.value.z == 0u &&
        input.r89.value.w == 0x3c003c00u && (input.r85.value.y & 0x40000000u) == 0u;
    if (selector > 5u || !uv_domain) { return qcm_mask_Profile_make(qcm_mask_issue_profile, false); }
    return qcm_mask_Profile_make(0u, true);
}

// F508–615: m9 selected no-animation/no-saturate UV route. Input is the original
// eeee TEXCOORDS.xy endpoint (preVS native R85 identity transformation qualified),
// not generic primary opacity UV and not sample-frequency color interpolation.
// R89.w half scales1/1, R89.z scroll0/0, R89.y highhalf spin0 are ACTUAL material
// values guarded above. Retain finite cb3[504].w and identity arithmetic groups.
qcm_mask_UV qcm_mask_m9_uv(qcm_mask_Profile profile, qcm_mask_Vec2Input texcoords, qcm_mask_BoolInput original_texcoords_qualified, qcm_mask_ScalarInput scene504_w_time) {
    uint issues = profile.issues | qcm_mask_vec2_issues(texcoords) |
        qcm_mask_qualification_issues(original_texcoords_qualified) |
        qcm_mask_scalar_issues(scene504_w_time);
    if (!profile.valid) { return qcm_mask_uv_failure(issues | qcm_mask_issue_qualification); }
    if (issues != 0u) { return qcm_mask_uv_failure(issues); }
    precise float p340 = scene504_w_time.value * 0.0;
    precise float p341 = frac(p340);
    precise float p342 = scene504_w_time.value * 0.0;
    precise float p343 = frac(p342);
    precise float p344 = scene504_w_time.value * 0.0;
    precise float p345 = frac(p344);
    precise float p346 = p345 * asfloat(0x40c90fdbu);
    precise float p347 = sin(p346);
    precise float p348 = cos(p346);
    precise float p349 = -0.0 - p347;
    precise float p350 = texcoords.value.x + (-0.5);
    precise float p351 = texcoords.value.y + (-0.5);
    precise float p352 = 1.0 * p350;
    precise float p353 = 1.0 * p351;
    precise float p354 = p352 + 0.5;
    precise float p355 = p353 + 0.5;
    precise float p356 = p348 * p354;
    precise float p357 = mad(p349, p355, p356);
    precise float p358 = p347 * p354;
    precise float p359 = mad(p348, p355, p358);
    precise float p360 = p357 + p341;
    precise float p361 = p359 + p343;
    precise float2 value = float2(p360, p361); // %398/%399 -> %404/%405.
    if (!qcm_mask_finite2(value)) {
        return qcm_mask_uv_failure(qcm_mask_issue_numeric_domain);
    }
    return qcm_mask_UV_make(0u, true, value);
}

// F174–193, F666–686. IP input order is x,y,w of original center-interpolated
// INTERPOLANT_POSITION, not builtin SV_Position. t35/s3 uses this gather address.
// scene39_z is checked nonnegative fptoui domain after ORIGINAL signed remainder;
// negative signed screen remainders are kept, never positive-modulo repaired.
qcm_mask_Address qcm_mask_gather_address(qcm_mask_Profile profile, qcm_mask_Vec3Input ip_xyw, qcm_mask_BoolInput original_ip_qualified, qcm_mask_Vec2Input camera6_xy, qcm_mask_ScalarInput camera7_x, qcm_mask_ScalarInput scene39_z, qcm_mask_ScalarInput scene39_w) {
    uint issues = profile.issues | qcm_mask_vec3_issues(ip_xyw) |
        qcm_mask_qualification_issues(original_ip_qualified) |
        qcm_mask_vec2_issues(camera6_xy) | qcm_mask_scalar_issues(camera7_x) |
        qcm_mask_scalar_issues(scene39_z) | qcm_mask_scalar_issues(scene39_w);
    if (!profile.valid) { return qcm_mask_address_failure(issues | qcm_mask_issue_qualification); }
    if (issues != 0u) { return qcm_mask_address_failure(issues); }
    if (ip_xyw.value.z == 0.0) { return qcm_mask_address_failure(qcm_mask_issue_numeric_domain); }
    precise float p26 = ip_xyw.value.x / ip_xyw.value.z;
    precise float p27 = ip_xyw.value.y / ip_xyw.value.z;
    precise float p28 = p26 + 1.0;
    precise float p29 = 1.0 - p27;
    precise float p35 = camera7_x.value * 0.5;
    precise float p36 = camera6_xy.value.x * p28;
    precise float p37 = p36 * p35;
    precise float p38 = camera6_xy.value.y * p29;
    precise float p39 = p38 * p35;
    precise float p434 = ip_xyw.value.z * 32.0;
    if (!qcm_mask_i32_domain(p434) || !qcm_mask_i32_domain(p37) || !qcm_mask_i32_domain(p39)) {
        return qcm_mask_address_failure(qcm_mask_issue_integer_domain);
    }
    int p435 = int(p434);
    int p436 = int(p37);
    int p437 = int(p39);
    precise float p438 = float(p436);
    precise float p439 = float(p437);
    precise float p440 = float(p435);
    precise float p441 = p440 * asfloat(0x42c13faau);
    precise float p442 = p440 * asfloat(0x4291e10eu);
    precise float p443 = p438 + p441;
    precise float p444 = p439 + p442;
    precise float p445 = p443 % 128.0;
    precise float p446 = p444 % 128.0;
    precise float p451 = scene39_z.value % 64.0;
    if (!qcm_mask_i32_domain(p445) || !qcm_mask_i32_domain(p446) || !qcm_mask_u32_domain(p451)) {
        return qcm_mask_address_failure(qcm_mask_issue_integer_domain);
    }
    int p447 = int(p445);
    int p448 = int(p446);
    uint p452 = uint(p451);
    precise float p453 = float(p447);
    precise float p454 = float(p448);
    precise float p455 = p453 + 0.5;
    precise float p456 = p454 + 0.5;
    precise float p457 = p455 * 0.0078125;
    precise float p458 = p456 * 0.0078125;
    precise float2 gather_uv = float2(p457, p458);
    if (!qcm_mask_finite2(gather_uv)) {
        return qcm_mask_address_failure(qcm_mask_issue_numeric_domain);
    }
    return qcm_mask_Address_make(0u, true, float2(p37, p39), p435,
        int2(p447, p448), gather_uv, p452, scene39_w.value);
}

// F734–751. Private scalar/vector helper; public caller always supplies i0..3.
float2 qcm_mask_tap_coordinate(float2 uv, float2 dx, float2 dy, uint packed, uint i) {
    uint p498 = i << 2u;
    uint p500 = (packed >> p498) & 3u;
    int p501 = int(p500) + (-1);
    precise float p502 = float(p501);
    uint p503 = p498 | 2u;
    uint p505 = (packed >> p503) & 3u;
    int p506 = int(p505) + (-1);
    precise float p507 = float(p506);
    precise float p508 = p502 * dx.x;
    precise float p509 = p502 * dx.y;
    precise float p510 = p508 + uv.x;
    precise float p511 = p509 + uv.y;
    precise float p512 = p507 * dy.x;
    precise float p513 = p507 * dy.y;
    precise float p514 = p510 + p512;
    precise float p515 = p511 + p513;
    return float2(p514, p515);
}

// F713–751. Caller provides actual ddx_fine/ddy_fine(%404/%405), not opacity
// derivatives. raw_camera7_w is asuint(cb2[7].w), not a numeric floatcast.
// Four literal calls avoid any dynamically indexed local/constant aggregate.
qcm_mask_Taps qcm_mask_four_tap_coordinates(qcm_mask_UV uv, qcm_mask_Vec2Input fine_dx, qcm_mask_Vec2Input fine_dy, qcm_mask_BoolInput fine_derivatives_qualified, qcm_mask_ScalarInput camera7_z, qcm_mask_U32Input raw_camera7_w) {
    uint issues = uv.issues | qcm_mask_vec2_issues(fine_dx) | qcm_mask_vec2_issues(fine_dy) |
        qcm_mask_qualification_issues(fine_derivatives_qualified) | qcm_mask_scalar_issues(camera7_z);
    if (!uv.valid) { return qcm_mask_taps_failure(issues | qcm_mask_issue_qualification); }
    if (issues != 0u) { return qcm_mask_taps_failure(issues); }
    if (!raw_camera7_w.provided) { return qcm_mask_taps_failure(qcm_mask_issue_missing); }
    precise float2 dx = float2(camera7_z.value * fine_dx.value.x, fine_dx.value.y * camera7_z.value);
    precise float2 dy = float2(camera7_z.value * fine_dy.value.x, fine_dy.value.y * camera7_z.value);
    if (!qcm_mask_finite2(dx) || !qcm_mask_finite2(dy)) {
        return qcm_mask_taps_failure(qcm_mask_issue_numeric_domain);
    }
    precise float2 uv0 = qcm_mask_tap_coordinate(uv.value, dx, dy, raw_camera7_w.value, 0u);
    precise float2 uv1 = qcm_mask_tap_coordinate(uv.value, dx, dy, raw_camera7_w.value, 1u);
    precise float2 uv2 = qcm_mask_tap_coordinate(uv.value, dx, dy, raw_camera7_w.value, 2u);
    precise float2 uv3 = qcm_mask_tap_coordinate(uv.value, dx, dy, raw_camera7_w.value, 3u);
    if (!qcm_mask_finite2(uv0) || !qcm_mask_finite2(uv1) ||
        !qcm_mask_finite2(uv2) || !qcm_mask_finite2(uv3)) {
        return qcm_mask_taps_failure(qcm_mask_issue_numeric_domain);
    }
    return qcm_mask_Taps_make(0u, true, uv0, uv1, uv2, uv3);
}

// F658–711. Gather MUST already have occurred at address.gather_uv/layer_u32
// through actual t35,space2/s3 with native DXIL ResRet lane0..3 order resolved.
// Original gather is before gate: even gate<=0 does not fabricate a missing input.
qcm_mask_Thresholds qcm_mask_thresholds(qcm_mask_Address address, qcm_mask_Vec4Input actual_gather, qcm_mask_BoolInput native_gather_qualified) {
    uint issues = address.issues | qcm_mask_vec4_issues(actual_gather) |
        qcm_mask_qualification_issues(native_gather_qualified);
    if (!address.valid) {
        return qcm_mask_Thresholds_make(issues | qcm_mask_issue_qualification, false, ((float4)(0.0)));
    }
    if (issues != 0u) { return qcm_mask_Thresholds_make(issues, false, ((float4)(0.0))); }
    if (address.threshold_gate > 0.0) {
        precise float low = asfloat(0x3b808081u);
        precise float high = asfloat(0x3f7efeffu);
        precise float p468 = max(actual_gather.value.x, low);
        precise float p469 = max(actual_gather.value.y, low);
        precise float p470 = max(actual_gather.value.z, low);
        precise float p471 = max(actual_gather.value.w, low);
        precise float p472 = min(p468, high);
        precise float p473 = min(p469, high);
        precise float p474 = min(p470, high);
        precise float p475 = min(p471, high);
        return qcm_mask_Thresholds_make(0u, true, float4(p472, p473, p474, p475));
    }
    return qcm_mask_Thresholds_make(0u, true, ((float4)(asfloat(0x3f008081u))));
}

// F752–777, F817–822. samples are four SampleBias(t74Native,s11,uv_i,bias0).R;
// caller qualifies actual BC4 view/SamplerState/tap association. original_scalar is the
// OWN center-interpolated eeee scalar and ace2 selector endpoint, not COLOR.x.
// Absent native descriptor does not establish original locator0. This candidate
// accepts only the explicit authored absent-locator0 preview and scalar literal1;
// nonzero locator/packed-byte scalar paths remain outside this qualification.
qcm_mask_Result qcm_mask_four_sample_result(qcm_mask_Taps taps, qcm_mask_Thresholds thresholds, qcm_mask_Vec4Input samples_r, qcm_mask_BoolInput native_samples_qualified, qcm_mask_ScalarInput original_scalar, qcm_mask_BoolInput absent_color_locator_zero_ready) {
    uint issues = taps.issues | thresholds.issues | qcm_mask_vec4_issues(samples_r) |
        qcm_mask_qualification_issues(native_samples_qualified) | qcm_mask_scalar_issues(original_scalar) |
        qcm_mask_qualification_issues(absent_color_locator_zero_ready);
    if (!taps.valid || !thresholds.valid) {
        return qcm_mask_result_failure(issues | qcm_mask_issue_qualification);
    }
    if (issues != 0u) { return qcm_mask_result_failure(issues); }
    if (original_scalar.value != 1.0) {
        return qcm_mask_result_failure(qcm_mask_issue_qualification);
    }
    if (any(samples_r.value < ((float4)(0.0))) || any(samples_r.value > ((float4)(1.0))) ||
        original_scalar.value < 0.0 || original_scalar.value > 1.0) {
        return qcm_mask_result_failure(qcm_mask_issue_range);
    }
    precise float m0 = samples_r.value.x * original_scalar.value;
    precise float minimum0 = min(m0, 1.0);
    uint bit0 = select(m0 > thresholds.value.x, 1u << 0u, 0u);
    uint coverage0 = bit0 | 0u;
    precise float m1 = samples_r.value.y * original_scalar.value;
    precise float minimum1 = min(m1, minimum0);
    uint bit1 = select(m1 > thresholds.value.y, 1u << 1u, 0u);
    uint coverage1 = bit1 | coverage0;
    precise float m2 = samples_r.value.z * original_scalar.value;
    precise float minimum2 = min(m2, minimum1);
    uint bit2 = select(m2 > thresholds.value.z, 1u << 2u, 0u);
    uint coverage2 = bit2 | coverage1;
    precise float m3 = samples_r.value.w * original_scalar.value;
    precise float minimum3 = min(m3, minimum2);
    uint bit3 = select(m3 > thresholds.value.w, 1u << 3u, 0u);
    uint coverage3 = bit3 | coverage2;
    uint minimum_bit = select(minimum3 < asfloat(0x3f7efeffu), 8u, 0u);
    return qcm_mask_Result_make(0u, true, coverage3, minimum3, minimum_bit, coverage3 == 0u);
}

// F817–822 original uint Target0 endpoint only; packed-normal Target1 is outside
// this mask core. No metadata write occurs after original zero-coverage discard.
qcm_mask_Metadata qcm_mask_minimum_metadata(qcm_mask_Result mask, qcm_mask_U32Input original_triid) {
    if (!mask.valid || mask.issues != 0u) {
        return qcm_mask_Metadata_make(mask.issues | qcm_mask_issue_qualification, false, false, 0u);
    }
    if (mask.zero_coverage_discard) { return qcm_mask_Metadata_make(0u, true, false, 0u); }
    if (!original_triid.provided) {
        return qcm_mask_Metadata_make(qcm_mask_issue_missing, false, false, 0u);
    }
    uint p569 = original_triid.value | mask.minimum_metadata_bit;
    uint p570 = p569 | 32u;
    return qcm_mask_Metadata_make(0u, true, true, p570);
}