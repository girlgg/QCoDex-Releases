// requires: qcm_cached_numeric
// PURE SOURCE CANDIDATE: exact own2e3c coefficient/bias word producer only.
// Native variant a4054d6fbf8ec605: FFMA.FTZ/RN at0x24060 and0x24070.
// Authored hFrame semantic endpoint is provided/qualified, finite and [0,1].
// No scene7/derivative/entity interpolation, live restoration or OriginalGPU claim.
// Integer pair arithmetic only; no float mad/casts, parser, compile or replay.
// Failed words are uncomputed placeholders, never valid coefficient/bias values.

static const uint qcm_hair_s_frame_coeff_issue_missing = 1u;
static const uint qcm_hair_s_frame_coeff_issue_profile = 2u;
static const uint qcm_hair_s_frame_coeff_issue_qualification = 4u;
static const uint qcm_hair_s_frame_coeff_issue_nonfinite = 8u;
static const uint qcm_hair_s_frame_coeff_issue_domain = 16u;
static const uint qcm_hair_s_frame_coeff_profile_own_sm120_static = 1u;
static const uint qcm_hair_s_frame_coeff_mantissa_k = 0x00fdfc4au;

struct qcm_HairSFrameCoeffWordInput { bool provided; uint value; };
qcm_HairSFrameCoeffWordInput qcm_HairSFrameCoeffWordInput_make(bool provided, uint value) { qcm_HairSFrameCoeffWordInput result_struct = {provided, value}; return result_struct; }struct qcm_HairSFrameCoeffQualification { bool provided; bool qualified; };
qcm_HairSFrameCoeffQualification qcm_HairSFrameCoeffQualification_make(bool provided, bool qualified) { qcm_HairSFrameCoeffQualification result_struct = {provided, qualified}; return result_struct; }struct qcm_HairSFrameCoeffInputs {
    qcm_HairSFrameCoeffQualification exact_identity;
    qcm_HairSFrameCoeffWordInput numeric_profile;
    qcm_HairSFrameCoeffWordInput h_frame;
    qcm_HairSFrameCoeffQualification authored_h_frame;
};
qcm_HairSFrameCoeffInputs qcm_HairSFrameCoeffInputs_make(qcm_HairSFrameCoeffQualification exact_identity, qcm_HairSFrameCoeffWordInput numeric_profile, qcm_HairSFrameCoeffWordInput h_frame, qcm_HairSFrameCoeffQualification authored_h_frame) { qcm_HairSFrameCoeffInputs result_struct = {exact_identity, numeric_profile, h_frame, authored_h_frame}; return result_struct; }struct qcm_HairSFrameCoeffWords {
    uint issues; bool computed; uint coefficient_word; uint bias_word;
};
qcm_HairSFrameCoeffWords qcm_HairSFrameCoeffWords_make(uint issues, bool computed, uint coefficient_word, uint bias_word) { qcm_HairSFrameCoeffWords result_struct = {issues, computed, coefficient_word, bias_word}; return result_struct; }uint qcm_hair_s_frame_coeff_qualification_issues(qcm_HairSFrameCoeffQualification p) {
    if ((!p.provided)) {
        return qcm_hair_s_frame_coeff_issue_missing;
    }
    if ((!p.qualified)) {
        return qcm_hair_s_frame_coeff_issue_qualification;
    }
    return 0u;
}

// Internal rational RN contract: numerator<2^48; denominator_shift16..45;
// only the positive normal exact C/B magnitudes proved in MATHEMATICAL_BOUNDS.
// Same RN algorithm as pinned shared, under this separately proved domain.
uint qcm_hair_s_frame_coeff_rational_rn_word(uint2 numerator, uint denominator_shift, bool negative) {
    if (((numerator.x | numerator.y) == 0u)) {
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
        // This producer's proven shift is1..24. The shared branch is retained.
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

// Shift helpers are INTERNAL, with product<2^48 and shift24..48.
// Quotient fits uint. No uint shift by32 is evaluated.
uint qcm_hair_s_frame_coeff_quotient_pair_shift(uint2 product, uint shift) {
    if ((shift < 32u)) {
        return (product.x >> shift) | (product.y << (32u - shift));
    }
    return product.y >> (shift - 32u);
}

uint2 qcm_hair_s_frame_coeff_remainder_pair_shift(uint2 product, uint shift) {
    if ((shift < 32u)) {
        return uint2(product.x & ((1u << shift) - 1u), 0u);
    }
    if ((shift == 32u)) {
        return uint2(product.x, 0u);
    }
    return uint2(product.x, product.y & ((1u << (shift - 32u)) - 1u));
}

// Contract: denominator shift24..48, so halfway_pair bit is23..47.
uint2 qcm_hair_s_frame_coeff_half_pair(uint shift) {
    uint half_bit = shift - 1u;
    if ((half_bit < 32u)) {
        return uint2(1u << half_bit, 0u);
    }
    return uint2(0u, 1u << (half_bit - 32u));
}

// C = RN_FTZ(5 - 4*h). h has already passed the public finite/unit guard.
uint qcm_hair_s_frame_coeff_coefficient_word(uint h_word) {
    uint exponent = (h_word >> 23u) & 0xffu;
    if ((exponent <= 102u)) {
        // Includes FTZ subnormal input and both zeros. 4*h < halfULP(5).
        return 0x40a00000u;
    }
    uint mantissa_h = 0x00800000u | (h_word & 0x007fffffu);
    uint denominator_shift = 148u - exponent; //21..45
    uint2 five_scaled = (uint2)0;
    if ((denominator_shift < 32u)) {
        five_scaled = qcm_cached_u32_shift_pair(5u, denominator_shift);
    } else {
        five_scaled = uint2(0u, 5u << (denominator_shift - 32u));
    }
    uint2 numerator = qcm_cached_u64_sub(five_scaled, uint2(mantissa_h, 0u));
    return qcm_hair_s_frame_coeff_rational_rn_word(numerator, denominator_shift, false);
}

// B = RN_FTZ(K*h - K), K word4f7dfc4a = mantissaK*2^8.
// h has already passed the public finite/unit guard.
uint qcm_hair_s_frame_coeff_bias_word(uint h_word) {
    uint exponent = (h_word >> 23u) & 0xffu;
    if ((exponent <= 101u)) {
        // Includes FTZ subnormal input/both zeros. Strictly <halfULP(K).
        // This threshold deliberately differs from coefficient's102 threshold.
        return 0xcf7dfc4au;
    }
    if ((exponent == 127u)) {
        // The public unit guard leaves only h=1 in this binade.
        // Original RN fused cancellation is +0, not -0.
        return 0u;
    }
    uint mantissa_h = 0x00800000u | (h_word & 0x007fffffu);
    if ((exponent == 126u)) {
        // h=mantissaH/2^24, B magnitude=mantissaK*(2^24-mantissaH)/2^16.
        uint difference = 0x01000000u - mantissa_h;
        uint2 numerator = qcm_cached_mul32x24(difference, qcm_hair_s_frame_coeff_mantissa_k);
        return qcm_hair_s_frame_coeff_rational_rn_word(numerator, 16u, true);
    }
    // exponent102..125: h<.5, product<2^48, denominator_shift25..48.
    // Exact B magnitude/256 is A=mantissaK-product/2^denominator_shift.
    // Use exact quotient/remainder to select A's binade, then one RN operation.
    uint2 product = qcm_cached_mul32x24(mantissa_h, qcm_hair_s_frame_coeff_mantissa_k);
    uint denominator_shift = 150u - exponent;
    uint quotient = qcm_hair_s_frame_coeff_quotient_pair_shift(product, denominator_shift);
    uint2 remainder = qcm_hair_s_frame_coeff_remainder_pair_shift(product, denominator_shift);
    uint integer_above = qcm_hair_s_frame_coeff_mantissa_k - quotient;
    bool has_remainder = (remainder.x | remainder.y) != 0u;
    bool finer = (integer_above < 0x00800000u) ||
        ((integer_above == 0x00800000u) && has_remainder);
    uint rounding_shift = select(finer, denominator_shift - 1u, denominator_shift);
    uint scaled_k = select(finer, qcm_hair_s_frame_coeff_mantissa_k << 1u, qcm_hair_s_frame_coeff_mantissa_k);
    uint rounding_quotient = qcm_hair_s_frame_coeff_quotient_pair_shift(product, rounding_shift);
    uint2 rounding_remainder = qcm_hair_s_frame_coeff_remainder_pair_shift(product, rounding_shift);
    uint2 halfway_pair = qcm_hair_s_frame_coeff_half_pair(rounding_shift);
    uint significant = scaled_k - rounding_quotient;
    bool at_half = (rounding_remainder.x == halfway_pair.x) && (rounding_remainder.y == halfway_pair.y);
    if ((qcm_cached_u64_ge(rounding_remainder, halfway_pair) &&
        (!at_half || ((significant & 1u) != 0u)))) {
        // Exact scaled magnitude is significant - fraction, not +fraction.
        significant = significant - 1u;
    }
    uint biased_exponent = select(finer, 157u, 158u);
    if ((significant == 0x01000000u)) {
        // A just below2^23 can round across the binade boundary.
        significant = significant >> 1u;
        biased_exponent = biased_exponent + 1u;
    }
    return 0x80000000u | (biased_exponent << 23u) | (significant & 0x007fffffu);
}

// Exact bounded coefficient/bias producer, conditional on the explicit authored
// h endpoint and own static primitive profile. Full scene7 interpolation remains
// pending; this function must not be represented as original runtime recovery.
qcm_HairSFrameCoeffWords qcm_hair_s_frame_coeff_generate_words(qcm_HairSFrameCoeffInputs p) {
    uint issues = qcm_hair_s_frame_coeff_qualification_issues(p.exact_identity) |
        qcm_hair_s_frame_coeff_qualification_issues(p.authored_h_frame);
    if ((!p.numeric_profile.provided || !p.h_frame.provided)) {
        issues = issues | qcm_hair_s_frame_coeff_issue_missing;
    }
    if ((p.numeric_profile.value != qcm_hair_s_frame_coeff_profile_own_sm120_static)) {
        issues = issues | qcm_hair_s_frame_coeff_issue_profile;
    }
    uint word = p.h_frame.value;
    uint magnitude = word & 0x7fffffffu;
    uint exponent = (word >> 23u) & 0xffu;
    if ((exponent == 255u)) {
        issues = issues | qcm_hair_s_frame_coeff_issue_nonfinite;
    }
    if (((magnitude > 0x3f800000u) ||
        (((word & 0x80000000u) != 0u) && (magnitude != 0u)))) {
        issues = issues | qcm_hair_s_frame_coeff_issue_domain;
    }
    if ((issues != 0u)) {
        return qcm_HairSFrameCoeffWords_make(issues, false, 0u, 0u);
    }
    return qcm_HairSFrameCoeffWords_make(0u, true,
        qcm_hair_s_frame_coeff_coefficient_word(word),
        qcm_hair_s_frame_coeff_bias_word(word));
}