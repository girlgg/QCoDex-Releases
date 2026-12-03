// requires: qcm_cached_numeric, qcm_hair_s_cached_numeric, qcm_hair_s_frame_coeff
// SOURCE-ONLY own2e3c F10984..11009 preview composition, exact variant a4054d6fbf8ec605.
// Coarse derivatives are caller-provided original-semantic endpoints of the SAME
// SATNv. No resources, derivatives, entry, renderer defaults or OriginalGPU claim.
// The prefix writes the ordered source expressions. Backend contraction, FTZ,
// native MUFU.SQRT and sample/quad arithmetic are NOT established by this source.
// Separate suffixes preserve source expressions OR explicitly compose the own
// cached integer C/B + affine/F2I/SAT leaf with that source-preview prefix.

static const uint qcm_hair_s_frame_issue_missing = 1u;
static const uint qcm_hair_s_frame_issue_qualification = 2u;
static const uint qcm_hair_s_frame_issue_nonfinite = 4u;
static const uint qcm_hair_s_frame_issue_domain = 8u;
static const uint qcm_hair_s_frame_issue_profile = 16u;
static const uint qcm_hair_s_frame_issue_dependency = 32u;
static const uint qcm_hair_s_frame_prefix_source_ordered = 1u;
// Local enums. These are never an implicit renderer/global selector alias.
// Source mode names the finite representable signed32 conversion domain only;
// it does not prove unfused/source-F32 backend bit equivalence.
static const uint qcm_hair_s_frame_conversion_source_signed32 = 1u;
static const uint qcm_hair_s_frame_conversion_own_cached_composition = 2u;

struct qcm_HairSFrameFloatInput { bool provided; float value; };
qcm_HairSFrameFloatInput qcm_HairSFrameFloatInput_make(bool provided, float value) { qcm_HairSFrameFloatInput result_struct = {provided, value}; return result_struct; }struct qcm_HairSFrameWordInput { bool provided; uint value; };
qcm_HairSFrameWordInput qcm_HairSFrameWordInput_make(bool provided, uint value) { qcm_HairSFrameWordInput result_struct = {provided, value}; return result_struct; }struct qcm_HairSFrameQualification { bool provided; bool qualified; };
qcm_HairSFrameQualification qcm_HairSFrameQualification_make(bool provided, bool qualified) { qcm_HairSFrameQualification result_struct = {provided, qualified}; return result_struct; }struct qcm_HairSFrameProducerInputs {
    qcm_HairSFrameQualification exact_identity;
    qcm_HairSFrameWordInput raw_r8_z;
    // Exact semantic endpoint %6543: SAT of original prepared-N dot view-V.
    // This function consumes it; it does not replace the N/V producer.
    qcm_HairSFrameFloatInput sat_nv;
    qcm_HairSFrameFloatInput coarse_dx_sat_nv;
    qcm_HairSFrameFloatInput coarse_dy_sat_nv;
    qcm_HairSFrameQualification same_sat_nv_coarse_quad;
    // %9337: original entity t11 record byte12, not material h or generic floor.
    qcm_HairSFrameFloatInput entity12;
    qcm_HairSFrameFloatInput scene7_y;
    qcm_HairSFrameFloatInput scene7_z;
    // Explicit authored original-semantic frame endpoints, not live restoration.
    qcm_HairSFrameQualification authored_frame_endpoints;
};
qcm_HairSFrameProducerInputs qcm_HairSFrameProducerInputs_make(qcm_HairSFrameQualification exact_identity, qcm_HairSFrameWordInput raw_r8_z, qcm_HairSFrameFloatInput sat_nv, qcm_HairSFrameFloatInput coarse_dx_sat_nv, qcm_HairSFrameFloatInput coarse_dy_sat_nv, qcm_HairSFrameQualification same_sat_nv_coarse_quad, qcm_HairSFrameFloatInput entity12, qcm_HairSFrameFloatInput scene7_y, qcm_HairSFrameFloatInput scene7_z, qcm_HairSFrameQualification authored_frame_endpoints) { qcm_HairSFrameProducerInputs result_struct = {exact_identity, raw_r8_z, sat_nv, coarse_dx_sat_nv, coarse_dy_sat_nv, same_sat_nv_coarse_quad, entity12, scene7_y, scene7_z, authored_frame_endpoints}; return result_struct; }struct qcm_HairSFrameSourcePayload {
    uint sat_nv_word; uint coarse_dx_word; uint coarse_dy_word;
    uint entity12_word; uint scene7_y_word; uint scene7_z_word;
    uint dx_squared_word; uint dy_squared_word; uint sum_squared_word;
    uint norm_word; uint maximum_word; uint t_word;
    uint scene_difference_word; uint h_frame_word; uint one_minus_nv_word;
    uint source_coefficient_word; uint source_bias_word;
};
qcm_HairSFrameSourcePayload qcm_HairSFrameSourcePayload_make(uint sat_nv_word, uint coarse_dx_word, uint coarse_dy_word, uint entity12_word, uint scene7_y_word, uint scene7_z_word, uint dx_squared_word, uint dy_squared_word, uint sum_squared_word, uint norm_word, uint maximum_word, uint t_word, uint scene_difference_word, uint h_frame_word, uint one_minus_nv_word, uint source_coefficient_word, uint source_bias_word) { qcm_HairSFrameSourcePayload result_struct = {sat_nv_word, coarse_dx_word, coarse_dy_word, entity12_word, scene7_y_word, scene7_z_word, dx_squared_word, dy_squared_word, sum_squared_word, norm_word, maximum_word, t_word, scene_difference_word, h_frame_word, one_minus_nv_word, source_coefficient_word, source_bias_word}; return result_struct; }struct qcm_HairSFrameProducerResult {
    uint issues; bool branch_enabled; bool computed; uint prefix_profile;
    qcm_HairSFrameSourcePayload source;
};
qcm_HairSFrameProducerResult qcm_HairSFrameProducerResult_make(uint issues, bool branch_enabled, bool computed, uint prefix_profile, qcm_HairSFrameSourcePayload source) { qcm_HairSFrameProducerResult result_struct = {issues, branch_enabled, computed, prefix_profile, source}; return result_struct; }struct qcm_HairSFrameFactorResult {
    uint issues; uint dependency_issues; bool branch_enabled; bool computed;
    uint prefix_profile; uint conversion_profile;
    uint coefficient_word; uint bias_word; uint affine_word;
    uint converted_word; uint factor_word;
};
qcm_HairSFrameFactorResult qcm_HairSFrameFactorResult_make(uint issues, uint dependency_issues, bool branch_enabled, bool computed, uint prefix_profile, uint conversion_profile, uint coefficient_word, uint bias_word, uint affine_word, uint converted_word, uint factor_word) { qcm_HairSFrameFactorResult result_struct = {issues, dependency_issues, branch_enabled, computed, prefix_profile, conversion_profile, coefficient_word, bias_word, affine_word, converted_word, factor_word}; return result_struct; }bool qcm_hair_s_frame_finite_word(uint word) {
    return ((word >> 23u) & 0xffu) != 255u;
}

bool qcm_hair_s_frame_nonnegative_unit_word(uint word) {
    uint magnitude = word & 0x7fffffffu;
    return (magnitude <= 0x3f800000u) &&
        (((word & 0x80000000u) == 0u) || (magnitude == 0u));
}

uint qcm_hair_s_frame_float_issues(qcm_HairSFrameFloatInput p) {
    uint issues = 0u;
    if ((!p.provided)) { issues = issues | qcm_hair_s_frame_issue_missing; }
    if ((!qcm_hair_s_frame_finite_word(asuint(p.value)))) {
        issues = issues | qcm_hair_s_frame_issue_nonfinite;
    }
    return issues;
}

uint qcm_hair_s_frame_qualification_issues(qcm_HairSFrameQualification p) {
    if ((!p.provided)) { return qcm_hair_s_frame_issue_missing; }
    if ((!p.qualified)) { return qcm_hair_s_frame_issue_qualification; }
    return 0u;
}

qcm_HairSFrameProducerResult qcm_hair_s_frame_empty_source(uint issues, bool branch_enabled) {
    return qcm_HairSFrameProducerResult_make(issues, branch_enabled, false,
        qcm_hair_s_frame_prefix_source_ordered,
        qcm_HairSFrameSourcePayload_make(0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
            0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u));
}

// Original F8106..08: ambient/frame is evaluated only when R8.z bit20 is CLEAR.
// Inactive means not executed, not factor0. All failure/inactive payloads are
// uncomputed; only a computed=true result can be consumed as actual frame data.
qcm_HairSFrameProducerResult qcm_hair_s_frame_source_producer(qcm_HairSFrameProducerInputs p) {
    uint issues = qcm_hair_s_frame_qualification_issues(p.exact_identity);
    if ((!p.raw_r8_z.provided)) { issues = issues | qcm_hair_s_frame_issue_missing; }
    if ((issues != 0u)) { return qcm_hair_s_frame_empty_source(issues, false); }
    bool branch_enabled = (p.raw_r8_z.value & 0x00100000u) == 0u;
    if ((!branch_enabled)) { return qcm_hair_s_frame_empty_source(0u, false); }
    issues = issues |
        qcm_hair_s_frame_qualification_issues(p.same_sat_nv_coarse_quad) |
        qcm_hair_s_frame_qualification_issues(p.authored_frame_endpoints) |
        qcm_hair_s_frame_float_issues(p.sat_nv) |
        qcm_hair_s_frame_float_issues(p.coarse_dx_sat_nv) |
        qcm_hair_s_frame_float_issues(p.coarse_dy_sat_nv) |
        qcm_hair_s_frame_float_issues(p.entity12) |
        qcm_hair_s_frame_float_issues(p.scene7_y) |
        qcm_hair_s_frame_float_issues(p.scene7_z);
    // Bounded authored preview bracket, not an assertion about captured scene7.
    // Coarse differences of finite SAT Nv quad endpoints lie in [-1,1].
    if ((!qcm_hair_s_frame_nonnegative_unit_word(asuint(p.sat_nv.value)) ||
        !qcm_hair_s_frame_nonnegative_unit_word(asuint(p.scene7_y.value)) ||
        !qcm_hair_s_frame_nonnegative_unit_word(asuint(p.scene7_z.value)) ||
        ((asuint(p.coarse_dx_sat_nv.value) & 0x7fffffffu) > 0x3f800000u) ||
        ((asuint(p.coarse_dy_sat_nv.value) & 0x7fffffffu) > 0x3f800000u))) {
        issues = issues | qcm_hair_s_frame_issue_domain;
    }
    if ((issues != 0u)) { return qcm_hair_s_frame_empty_source(issues, true); }
    // Literal SSA order, no ordinary mad and no source-expression substitution.
    precise float dx_squared = p.coarse_dx_sat_nv.value * p.coarse_dx_sat_nv.value; // %9445
    precise float dy_squared = p.coarse_dy_sat_nv.value * p.coarse_dy_sat_nv.value; // %9446
    precise float sum_squared = dy_squared + dx_squared; // %9447, order retained
    precise float norm_value = sqrt(sum_squared); // %9448; native MUFU not bit-port claimed
    precise float maximum_value = max(norm_value, p.entity12.value); // %9449
    precise float t_value = clamp(maximum_value, 0.0, 1.0); // %9450, ONLY original SAT
    precise float scene_difference = p.scene7_z.value - p.scene7_y.value; // %9454
    precise float interpolation_product = scene_difference * t_value; // %9455
    precise float h_frame = interpolation_product + p.scene7_y.value; // %9456
    precise float h_times_four = h_frame * 4.0; // %9457
    precise float source_coefficient = 5.0 - h_times_four; // %9458
    precise float one_minus_nv = 1.0 - p.sat_nv.value; // %9459, SAME input Nv
    precise float positive_magic = asfloat(0x4f7dfc4au);
    precise float bias_product = h_frame * positive_magic; // %9460
    precise float source_bias = bias_product + (-positive_magic); // %9461
    if ((!qcm_hair_s_frame_finite_word(asuint(dx_squared)) ||
        !qcm_hair_s_frame_finite_word(asuint(dy_squared)) ||
        !qcm_hair_s_frame_finite_word(asuint(sum_squared)) ||
        !qcm_hair_s_frame_finite_word(asuint(norm_value)) ||
        !qcm_hair_s_frame_finite_word(asuint(maximum_value)) ||
        !qcm_hair_s_frame_finite_word(asuint(t_value)) ||
        !qcm_hair_s_frame_finite_word(asuint(scene_difference)) ||
        !qcm_hair_s_frame_finite_word(asuint(interpolation_product)) ||
        !qcm_hair_s_frame_finite_word(asuint(h_frame)) ||
        !qcm_hair_s_frame_finite_word(asuint(source_coefficient)) ||
        !qcm_hair_s_frame_finite_word(asuint(one_minus_nv)) ||
        !qcm_hair_s_frame_finite_word(asuint(bias_product)) ||
        !qcm_hair_s_frame_finite_word(asuint(source_bias)))) {
        issues = issues | qcm_hair_s_frame_issue_nonfinite;
    }
    if ((!qcm_hair_s_frame_nonnegative_unit_word(asuint(h_frame)) ||
        (asuint(one_minus_nv) > 0x3f800000u))) {
        // Reject a produced word outside the bounded leaf domain, never clamp h.
        issues = issues | qcm_hair_s_frame_issue_domain;
    }
    if ((issues != 0u)) { return qcm_hair_s_frame_empty_source(issues, true); }
    return qcm_HairSFrameProducerResult_make(0u, true, true,
        qcm_hair_s_frame_prefix_source_ordered,
        qcm_HairSFrameSourcePayload_make(
            asuint(p.sat_nv.value), asuint(p.coarse_dx_sat_nv.value),
            asuint(p.coarse_dy_sat_nv.value), asuint(p.entity12.value),
            asuint(p.scene7_y.value), asuint(p.scene7_z.value),
            asuint(dx_squared), asuint(dy_squared),
            asuint(sum_squared), asuint(norm_value),
            asuint(maximum_value), asuint(t_value),
            asuint(scene_difference), asuint(h_frame),
            asuint(one_minus_nv), asuint(source_coefficient),
            asuint(source_bias)));
}

qcm_HairSFrameFactorResult qcm_hair_s_frame_empty_factor(uint issues, uint dependency_issues, bool branch_enabled, uint conversion_profile) {
    return qcm_HairSFrameFactorResult_make(issues, dependency_issues, branch_enabled, false,
        qcm_hair_s_frame_prefix_source_ordered, conversion_profile,
        0u, 0u, 0u, 0u, 0u);
}

// DXIL Saturate semantic on a reinterpreted signed32 result. Unlike the own
// cached FADD.FTZ.SAT suffix, this SOURCE helper preserves positive subnormal
// words. NaN -> +0; negative -> +0; positive values above1 ->1.
uint qcm_hair_s_frame_source_sat_word(uint word) {
    uint exponent = (word >> 23u) & 0xffu;
    uint fraction = word & 0x007fffffu;
    if ((((word & 0x80000000u) != 0u) ||
        ((exponent == 255u) && (fraction != 0u)))) { return 0u; }
    if ((word > 0x3f800000u)) { return 0x3f800000u; }
    return word;
}

// Consume an unchanged successful result from source_producer, never forge a
// result or set computed=true to bypass its formulas/domain/provenance checks.
// The local selected suffix never upgrades the preceding source prefix.
qcm_HairSFrameFactorResult qcm_hair_s_frame_factor_from_source_producer(qcm_HairSFrameProducerResult p, qcm_HairSFrameWordInput conversion_profile) {
    if ((p.issues != 0u)) {
        return qcm_hair_s_frame_empty_factor(p.issues, 0u, p.branch_enabled, conversion_profile.value);
    }
    if ((!p.branch_enabled)) {
        return qcm_hair_s_frame_empty_factor(0u, 0u, false, conversion_profile.value);
    }
    uint issues = 0u;
    if ((!p.computed)) { issues = issues | qcm_hair_s_frame_issue_dependency; }
    if ((p.prefix_profile != qcm_hair_s_frame_prefix_source_ordered)) {
        issues = issues | qcm_hair_s_frame_issue_profile;
    }
    if ((!conversion_profile.provided)) { issues = issues | qcm_hair_s_frame_issue_missing; }
    if (((conversion_profile.value != qcm_hair_s_frame_conversion_source_signed32) &&
        (conversion_profile.value != qcm_hair_s_frame_conversion_own_cached_composition))) {
        issues = issues | qcm_hair_s_frame_issue_profile;
    }
    if ((issues != 0u)) {
        return qcm_hair_s_frame_empty_factor(issues, 0u, true, conversion_profile.value);
    }
    if ((conversion_profile.value == qcm_hair_s_frame_conversion_source_signed32)) {
        int signed_input = asint(p.source.one_minus_nv_word); // %9462
        precise float integer_float = float(signed_input); // %9463, source sitofp
        precise float affine_product = asfloat(p.source.source_coefficient_word) * integer_float; // %9464
        precise float affine = asfloat(p.source.source_bias_word) + affine_product; // %9465
        if ((!qcm_hair_s_frame_finite_word(asuint(integer_float)) ||
            !qcm_hair_s_frame_finite_word(asuint(affine_product)) ||
            !qcm_hair_s_frame_finite_word(asuint(affine)))) {
            return qcm_hair_s_frame_empty_factor(qcm_hair_s_frame_issue_nonfinite,
                0u, true, conversion_profile.value);
        }
        // Original DXIL fptosi domain: -2^31 <= finite float < +2^31.
        // No cast is evaluated before this guard; no saturation/epsilon added.
        if (((affine < -2147483648.0) || (affine >= 2147483648.0))) {
            return qcm_hair_s_frame_empty_factor(qcm_hair_s_frame_issue_domain,
                0u, true, conversion_profile.value);
        }
        uint converted_word = asuint(int(affine)); // %9466/67
        return qcm_HairSFrameFactorResult_make(0u, 0u, true, true,
            p.prefix_profile, conversion_profile.value,
            p.source.source_coefficient_word, p.source.source_bias_word,
            asuint(affine), converted_word,
            qcm_hair_s_frame_source_sat_word(converted_word)); // %9468
    }
    // Explicit preview composition: source-produced h / one-minus-Nv words
    // followed by own cached fused C/B + affine/F2I/FTZ-SAT integer leaves.
    // C/B relation is COMPUTED, never supplied via a ready/range-only promise.
    qcm_HairSFrameCoeffWords coefficients = qcm_hair_s_frame_coeff_generate_words(qcm_HairSFrameCoeffInputs_make(
        qcm_HairSFrameCoeffQualification_make(true, true),
        qcm_HairSFrameCoeffWordInput_make(true, qcm_hair_s_frame_coeff_profile_own_sm120_static),
        qcm_HairSFrameCoeffWordInput_make(true, p.source.h_frame_word),
        qcm_HairSFrameCoeffQualification_make(true, true)));
    if (((coefficients.issues != 0u) || !coefficients.computed)) {
        return qcm_hair_s_frame_empty_factor(qcm_hair_s_frame_issue_dependency,
            coefficients.issues, true, conversion_profile.value);
    }
    uint affine_word = qcm_hair_s_cached_bounded_affine_rn_word(
        p.source.one_minus_nv_word, coefficients.coefficient_word, coefficients.bias_word);
    uint converted_word = qcm_cached_f2i_rzi_ftz_word(affine_word);
    return qcm_HairSFrameFactorResult_make(0u, 0u, true, true,
        p.prefix_profile, conversion_profile.value,
        coefficients.coefficient_word, coefficients.bias_word,
        affine_word, converted_word, qcm_cached_add_zero_ftz_sat_word(converted_word));
}