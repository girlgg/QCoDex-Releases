// requires: qcm_cached_numeric
// PURE SOURCE CANDIDATE. No compiler, parser, GPU or numeric replay was run.
// Exact own PS2e3c / cache variant a4054d6fbf8ec605, inferred SM120 primitives.
// No complete S, original GPU observation, renderer default, resource or entry.
// The word leaf is exact in its proved integer domain; preceding source F32,
// fusion/FTZ/MUFU/quad production and backend word conformity remain separate.
// Failed payloads are uncomputed: never use value_word as valid S or coverage.

static const uint qcm_hair_s_cached_issue_missing = 1u;
static const uint qcm_hair_s_cached_issue_profile = 2u;
static const uint qcm_hair_s_cached_issue_qualification = 4u;
static const uint qcm_hair_s_cached_issue_nonfinite = 8u;
static const uint qcm_hair_s_cached_issue_domain = 16u;
static const uint qcm_hair_s_cached_issue_producer = 32u;

// Local enum only. No implicit mapping from a renderer/global numeric selector.
// This value names static inference, never OriginalGPU or whole native S.
static const uint qcm_hair_s_cached_profile_own_sm120_static = 1u;

struct qcm_HairSCachedWordInput { bool provided; uint value; };
qcm_HairSCachedWordInput qcm_HairSCachedWordInput_make(bool provided, uint value) { qcm_HairSCachedWordInput result_struct = {provided, value}; return result_struct; }struct qcm_HairSCachedQualification { bool provided; bool qualified; };
qcm_HairSCachedQualification qcm_HairSCachedQualification_make(bool provided, bool qualified) { qcm_HairSCachedQualification result_struct = {provided, qualified}; return result_struct; }struct qcm_HairSCachedWordResult { uint issues; bool computed; uint value_word; };
qcm_HairSCachedWordResult qcm_HairSCachedWordResult_make(uint issues, bool computed, uint value_word) { qcm_HairSCachedWordResult result_struct = {issues, computed, value_word}; return result_struct; }struct qcm_HairSCachedFrameLeafInputs {
    qcm_HairSCachedQualification exact_identity;
    qcm_HairSCachedWordInput numeric_profile;
    qcm_HairSCachedWordInput scene7_y;
    qcm_HairSCachedWordInput scene7_z;
    qcm_HairSCachedWordInput sat_nv;
    qcm_HairSCachedWordInput coarse_dx_nv;
    qcm_HairSCachedWordInput coarse_dy_nv;
    qcm_HairSCachedWordInput entity12;
    qcm_HairSCachedWordInput h_frame;
    qcm_HairSCachedWordInput coefficient;
    qcm_HairSCachedWordInput bias;
    qcm_HairSCachedWordInput one_minus_nv;
    qcm_HairSCachedQualification original_sample_quad;
    // The SAME F10984..11002 producer, with authored hFrame in [0,1].
    // This library does not compute or validate the full recurrence from y/z.
    // Missing native state is not evidence for this qualification.
    qcm_HairSCachedQualification original_frame_producer;
    // F11000 native FADD.FTZ(1-SATNv), same Nv as the coarse/hFrame producer.
    qcm_HairSCachedQualification original_input_expression;
};struct qcm_HairSCachedMainLobeInputs {
    qcm_HairSCachedQualification exact_identity;
    qcm_HairSCachedWordInput numeric_profile;
    qcm_HairSCachedWordInput roughness_fourth_power;
    // Own F11423..25 or F11479..82, from the original effective G endpoint.
    // Normal/t84/filter/scene85 mode, branch and F32 qualifications remain caller-owned.
    qcm_HairSCachedQualification original_lobe_producer;
};
qcm_HairSCachedMainLobeInputs qcm_HairSCachedMainLobeInputs_make(qcm_HairSCachedQualification exact_identity, qcm_HairSCachedWordInput numeric_profile, qcm_HairSCachedWordInput roughness_fourth_power, qcm_HairSCachedQualification original_lobe_producer) { qcm_HairSCachedMainLobeInputs result_struct = {exact_identity, numeric_profile, roughness_fourth_power, original_lobe_producer}; return result_struct; }bool qcm_hair_s_cached_finite_word(uint word) {
    return ((word >> 23u) & 0xffu) != 0xffu;
}

bool qcm_hair_s_cached_nonnegative_unit_word(uint word) {
    uint magnitude = word & 0x7fffffffu;
    return (magnitude <= 0x3f800000u) &&
        (((word & 0x80000000u) == 0u) || (magnitude == 0u));
}

uint qcm_hair_s_cached_f32_input_issues(qcm_HairSCachedWordInput p) {
    uint issues = 0u;
    if ((!p.provided)) {
        issues = issues | qcm_hair_s_cached_issue_missing;
    }
    if ((!qcm_hair_s_cached_finite_word(p.value))) {
        issues = issues | qcm_hair_s_cached_issue_nonfinite;
    }
    return issues;
}

uint qcm_hair_s_cached_qualification_issues(qcm_HairSCachedQualification p) {
    if ((!p.provided)) {
        return qcm_hair_s_cached_issue_missing;
    }
    if ((!p.qualified)) {
        return qcm_hair_s_cached_issue_qualification;
    }
    return 0u;
}

uint qcm_hair_s_cached_profile_issues(qcm_HairSCachedWordInput p) {
    if ((!p.provided)) {
        return qcm_hair_s_cached_issue_missing;
    }
    if ((p.value != qcm_hair_s_cached_profile_own_sm120_static)) {
        return qcm_hair_s_cached_issue_profile;
    }
    return 0u;
}

// Same rounding algorithm as pinned qcm_cached_rational_rn_word, with a NEW
// separately proved contract: 0 <= numerator < 2^56, denominator_shift21..23.
// The shared function's published fixed domain21/22/24 is not silently widened.
// Every nonzero exact value is >=2^-23 and <2^35. RN may reach2^35; all values
// remain normal and finite. FTZ of this leaf's FMA inputs/result is identity.
uint qcm_hair_s_cached_rational_rn_word(uint2 numerator, uint denominator_shift, bool negative) {
    if (((numerator.x | numerator.y) == 0u)) {
        // Exact cancellation under round-to-nearest is +0.
        return 0u;
    }
    uint leading = (uint)0;
    if ((numerator.y != 0u)) {
        leading = 63u - (31u - uint(firstbithigh(numerator.y)));
    } else {
        leading = 31u - (31u - uint(firstbithigh(numerator.x)));
    }
    uint significant = (uint)0;
    if ((leading <= 23u)) {
        significant = numerator.x << (23u - leading);
    } else {
        uint shift = leading - 23u;
        // shift is1..32; this branch prevents shifting a uint by32.
        if ((shift == 32u)) {
            significant = numerator.y;
        } else {
            significant = (numerator.x >> shift) |
                (numerator.y << (32u - shift));
        }
        uint round_bit = (numerator.x >> (shift - 1u)) & 1u;
        uint sticky = numerator.x & ((1u << (shift - 1u)) - 1u);
        if (((round_bit != 0u) &&
            ((sticky != 0u) || ((significant & 1u) != 0u)))) {
            significant = significant + 1u;
        }
        if ((significant == 0x01000000u)) {
            significant = significant >> 1u;
            leading = leading + 1u;
        }
    }
    uint sign_word = select(negative, 0x80000000u, 0u);
    uint exponent_word = (leading + 127u - denominator_shift) << 23u;
    return sign_word | exponent_word | (significant & 0x007fffffu);
}

// INTERNAL PROVED-DOMAIN LEAF. Caller first validates the public typed inputs.
// coefficient_word: finite positive [1,5], exp127..129, 24-bit mantissa.
// bias_word: +0 OR negative finite magnitude [0x437dfc4a,0x4f7dfc4a].
// For nonzero bias, exp134..158, so its mantissa alignment shift5..31.
// Bias is represented exactly as a mantissa pair; it is NEVER cast to integer.
uint qcm_hair_s_cached_bounded_affine_rn_word(uint input_word, uint coefficient_word, uint bias_word) {
    uint coefficient_exponent = (coefficient_word >> 23u) & 0xffu;
    uint denominator_shift = 150u - coefficient_exponent;
    uint coefficient_mantissa = 0x00800000u | (coefficient_word & 0x007fffffu);
    bool q_negative = (input_word & 0x80000000u) != 0u;
    uint q_magnitude = qcm_cached_i2fp_quantized_magnitude(input_word);
    uint2 product = qcm_cached_mul32x24(q_magnitude, coefficient_mantissa);
    uint2 aligned_bias = ((uint2)(0u));
    if ((bias_word != 0u)) {
        uint bias_exponent = (bias_word >> 23u) & 0xffu;
        uint bias_mantissa = 0x00800000u | (bias_word & 0x007fffffu);
        uint bias_shift = bias_exponent - coefficient_exponent;
        aligned_bias = qcm_cached_u32_shift_pair(bias_mantissa, bias_shift);
    }
    uint2 numerator = (uint2)0;
    bool negative = (bool)0;
    if ((q_negative)) {
        // Bias is nonpositive; adding its magnitude is the same-sign case.
        numerator = qcm_cached_u64_add(product, aligned_bias);
        negative = true;
    } else if ((qcm_cached_u64_ge(product, aligned_bias))) {
        numerator = qcm_cached_u64_sub(product, aligned_bias);
        negative = false;
    } else {
        numerator = qcm_cached_u64_sub(aligned_bias, product);
        negative = true;
    }
    return qcm_hair_s_cached_rational_rn_word(numerator, denominator_shift, negative);
}

// Own F11003..11009, native0x23c40 /0x240b0 /0x24100 /0x24250.
// Coefficient/bias are the original dynamic frame words, NOT material h=0.
// This exports only the affine+F2I+reinterpret+SAT leaf. It does not compute
// derivatives, interpolation, original coef/bias producers or complete frame S.
qcm_HairSCachedWordResult qcm_hair_s_cached_frame_factor_word(qcm_HairSCachedFrameLeafInputs p) {
    uint issues = qcm_hair_s_cached_qualification_issues(p.exact_identity) |
        qcm_hair_s_cached_profile_issues(p.numeric_profile) |
        qcm_hair_s_cached_qualification_issues(p.original_sample_quad) |
        qcm_hair_s_cached_qualification_issues(p.original_frame_producer) |
        qcm_hair_s_cached_qualification_issues(p.original_input_expression);
    issues = issues |
        qcm_hair_s_cached_f32_input_issues(p.scene7_y) |
        qcm_hair_s_cached_f32_input_issues(p.scene7_z) |
        qcm_hair_s_cached_f32_input_issues(p.sat_nv) |
        qcm_hair_s_cached_f32_input_issues(p.coarse_dx_nv) |
        qcm_hair_s_cached_f32_input_issues(p.coarse_dy_nv) |
        qcm_hair_s_cached_f32_input_issues(p.entity12) |
        qcm_hair_s_cached_f32_input_issues(p.h_frame) |
        qcm_hair_s_cached_f32_input_issues(p.coefficient) |
        qcm_hair_s_cached_f32_input_issues(p.bias) |
        qcm_hair_s_cached_f32_input_issues(p.one_minus_nv);
    if ((!qcm_hair_s_cached_nonnegative_unit_word(p.sat_nv.value) ||
        !qcm_hair_s_cached_nonnegative_unit_word(p.h_frame.value) ||
        (p.one_minus_nv.value > 0x3f800000u))) {
        issues = issues | qcm_hair_s_cached_issue_domain;
    }
    uint h_magnitude = p.h_frame.value & 0x7fffffffu;
    uint coefficient_word = p.coefficient.value;
    uint bias_word = p.bias.value;
    uint bias_magnitude = bias_word & 0x7fffffffu;
    if (((coefficient_word < 0x3f800000u) || (coefficient_word > 0x40a00000u))) {
        issues = issues | qcm_hair_s_cached_issue_domain;
    }
    if ((h_magnitude == 0x3f800000u)) {
        if (((coefficient_word != 0x3f800000u) || (bias_word != 0u))) {
            issues = issues | qcm_hair_s_cached_issue_producer;
        }
    } else {
        if (((coefficient_word < 0x3f800002u) ||
            ((bias_word & 0x80000000u) == 0u) ||
            (bias_magnitude < 0x437dfc4au) ||
            (bias_magnitude > 0x4f7dfc4au))) {
            issues = issues | qcm_hair_s_cached_issue_domain;
        }
        if (((h_magnitude == 0u) &&
            ((coefficient_word != 0x40a00000u) || (bias_word != 0xcf7dfc4au)))) {
            issues = issues | qcm_hair_s_cached_issue_producer;
        }
        if (((h_magnitude == 0x3f7fffffu) &&
            ((coefficient_word != 0x3f800002u) || (bias_word != 0xc37dfc4au)))) {
            issues = issues | qcm_hair_s_cached_issue_producer;
        }
    }
    if ((issues != 0u)) {
        return qcm_HairSCachedWordResult_make(issues, false, 0u);
    }
    uint affine_word = qcm_hair_s_cached_bounded_affine_rn_word(
        p.one_minus_nv.value, coefficient_word, bias_word);
    uint converted_word = qcm_cached_f2i_rzi_ftz_word(affine_word);
    return qcm_HairSCachedWordResult_make(0u, true,
        qcm_cached_add_zero_ftz_sat_word(converted_word));
}

// Own F11463..68 /F11514..19; native coefficient0x3f3fb98c and
// bias0x4d7f13e2 exactly match pinned qcm_cached_power07489_word.
// No original final SAT exists at either lobe site.
qcm_HairSCachedWordResult qcm_hair_s_cached_main_lobe_word(qcm_HairSCachedMainLobeInputs p) {
    uint issues = qcm_hair_s_cached_qualification_issues(p.exact_identity) |
        qcm_hair_s_cached_profile_issues(p.numeric_profile) |
        qcm_hair_s_cached_qualification_issues(p.original_lobe_producer) |
        qcm_hair_s_cached_f32_input_issues(p.roughness_fourth_power);
    uint r4_word = p.roughness_fourth_power.value;
    uint exponent = (r4_word >> 23u) & 0xffu;
    if ((((r4_word & 0x80000000u) != 0u) || (exponent == 0u) || (exponent == 255u))) {
        // Original .03 floor followed by finite squares has positive normal r4.
        issues = issues | qcm_hair_s_cached_issue_domain;
    }
    if ((issues != 0u)) {
        return qcm_HairSCachedWordResult_make(issues, false, 0u);
    }
    return qcm_HairSCachedWordResult_make(0u, true, qcm_cached_power07489_word(r4_word));
}