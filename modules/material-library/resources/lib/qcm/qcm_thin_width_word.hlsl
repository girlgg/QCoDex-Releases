// requires: qcm_cached_numeric
// Private own7af finite width-prefix reference.
// Exact endpoint encodings, integer RN/FTZ reference; no original quad/MUFU claim.
// Requires the unchanged qcm_cached_numeric.wgsl utilities and .07489 word leaf.
// FTZ occurs only at the original operand/result boundaries. No new SAT or cap.

struct qcm_ThinWidthWordInput {
    uint selected_scale_word;
    uint filtered_smoothness_word;
    uint width_word;
    bool provided;
    bool semantic_qualified;
};
qcm_ThinWidthWordInput qcm_ThinWidthWordInput_make(uint selected_scale_word, uint filtered_smoothness_word, uint width_word, bool provided, bool semantic_qualified) { qcm_ThinWidthWordInput result_struct = {selected_scale_word, filtered_smoothness_word, width_word, provided, semantic_qualified}; return result_struct; }struct qcm_ThinWidthWordResult {
    bool success;
    uint issues;
    uint effective_word;
    uint q_word;
    uint alpha_word;
    uint alpha2_word;
    uint alpha4_word;
    uint p_word;
    uint d_word;
    uint r_word;
    uint factor_word;
};struct qcm_ThinWidthDecodedWord {
    uint sign_word;
    uint mantissa;
    int exponent;
    bool valid;
};
qcm_ThinWidthDecodedWord qcm_ThinWidthDecodedWord_make(uint sign_word, uint mantissa, int exponent, bool valid) { qcm_ThinWidthDecodedWord result_struct = {sign_word, mantissa, exponent, valid}; return result_struct; }struct qcm_ThinWidthPrimitiveWord {
    uint word;
    bool valid;
};
qcm_ThinWidthPrimitiveWord qcm_ThinWidthPrimitiveWord_make(uint word, bool valid) { qcm_ThinWidthPrimitiveWord result_struct = {word, valid}; return result_struct; }// Private issue namespace. These are ordered material input/domain failures;
// never OR these values into a shared renderer/status namespace.
static const uint qcm_thin_width_issue_missing = 0x00000001u;
static const uint qcm_thin_width_issue_qualification = 0x00000002u;
static const uint qcm_thin_width_issue_scale_input = 0x00000004u;
static const uint qcm_thin_width_issue_filtered_input = 0x00000008u;
static const uint qcm_thin_width_issue_width_input = 0x00000010u;
static const uint qcm_thin_width_issue_effective = 0x00000020u;
static const uint qcm_thin_width_issue_q = 0x00000040u;
static const uint qcm_thin_width_issue_alpha = 0x00000080u;
static const uint qcm_thin_width_issue_alpha2 = 0x00000100u;
static const uint qcm_thin_width_issue_alpha4 = 0x00000200u;
static const uint qcm_thin_width_issue_power = 0x00000400u;
static const uint qcm_thin_width_issue_denominator = 0x00000800u;
static const uint qcm_thin_width_issue_nsw = 0x00001000u;
static const uint qcm_thin_width_issue_reciprocal = 0x00002000u;
static const uint qcm_thin_width_issue_factor = 0x00004000u;

qcm_ThinWidthDecodedWord qcm_thin_width_decode_finite_word(uint input_word) {
    uint sign_word = input_word & 0x80000000u;
    uint encoded_exponent = (input_word >> 23u) & 255u;
    if ((encoded_exponent == 255u)) {
        return qcm_ThinWidthDecodedWord_make(sign_word, 0u, 0, false);
    }
    if ((encoded_exponent == 0u)) {
        // Original operand FTZ retains the sign of zero/subnormal.
        return qcm_ThinWidthDecodedWord_make(sign_word, 0u, 0, true);
    }
    return qcm_ThinWidthDecodedWord_make(
        sign_word, (input_word & 0x007fffffu) | 0x00800000u,
        int(encoded_exponent) - 127, true);
}

uint qcm_thin_width_pair_leading(uint2 magnitude) {
    // Callee precondition: magnitude != 0. All callers test this first.
    if ((magnitude.y != 0u)) {
        return 63u - (31u - uint(firstbithigh(magnitude.y)));
    }
    return 31u - (31u - uint(firstbithigh(magnitude.x)));
}

uint2 qcm_thin_width_shift_right_jam(uint2 magnitude, uint shift_count) {
    if ((shift_count == 0u)) {
        return magnitude;
    }
    if ((shift_count < 32u)) {
        // Here shift_count and 32-shift_count are both 1..31.
        uint discarded = magnitude.x & ((1u << shift_count) - 1u);
        uint low_word = (magnitude.x >> shift_count) |
            (magnitude.y << (32u - shift_count));
        return uint2(low_word | select(discarded != 0u, 1u, 0u), magnitude.y >> shift_count);
    }
    if ((shift_count == 32u)) {
        return uint2(magnitude.y | select(magnitude.x != 0u, 1u, 0u), 0u);
    }
    if ((shift_count < 64u)) {
        // Here high_shift is 1..31; no shift by 32/64 is evaluated.
        uint high_shift = shift_count - 32u;
        uint discarded = magnitude.x |
            (magnitude.y & ((1u << high_shift) - 1u));
        return uint2((magnitude.y >> high_shift) |
                select(discarded != 0u, 1u, 0u), 0u);
    }
    return uint2(select((magnitude.x | magnitude.y) != 0u, 1u, 0u), 0u);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_pack_rn_ftz_word(uint2 magnitude, int binary_scale, uint sign_word) {
    // Private callers prove M<2^62 and -298<=binary_scale<=208.
    // The wider defensive scale gate prevents any signed exponent overflow.
    if (((magnitude.y >= 0x40000000u) ||
        (binary_scale < -400) || (binary_scale > 256) ||
        ((sign_word & 0x7fffffffu) != 0u))) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    if (((magnitude.x | magnitude.y) == 0u)) {
        return qcm_ThinWidthPrimitiveWord_make(sign_word, true);
    }
    uint leading = qcm_thin_width_pair_leading(magnitude);
    int unbiased_exponent = int(leading) + binary_scale;
    if ((unbiased_exponent <= -128)) {
        return qcm_ThinWidthPrimitiveWord_make(sign_word, true);
    }
    if ((unbiased_exponent == -127)) {
        // RN occurs BEFORE result FTZ. This boundary can round to min-normal.
        if ((leading < 23u)) {
            return qcm_ThinWidthPrimitiveWord_make(sign_word, true);
        }
        uint midpoint_shift = leading - 23u; // 0..38, since leading<=61.
        uint2 midpoint = (uint2)0;
        if ((midpoint_shift == 0u)) {
            midpoint = uint2(0x00ffffffu, 0u);
        } else if ((midpoint_shift < 32u)) {
            midpoint = qcm_cached_u32_shift_pair(0x00ffffffu, midpoint_shift);
        } else {
            // midpoint_shift-32 is 0..6; no negative exponent becomes uint.
            midpoint = uint2(0u, 0x00ffffffu << (midpoint_shift - 32u));
        }
        if ((qcm_cached_u64_ge(magnitude, midpoint))) {
            // The midpoint tie selects the even min-normal encoding.
            return qcm_ThinWidthPrimitiveWord_make(sign_word | 0x00800000u, true);
        }
        return qcm_ThinWidthPrimitiveWord_make(sign_word, true);
    }

    // Reuse the existing RN helper only at its original N<2^56 / denom24 domain.
    uint compression = 0u;
    if ((leading > 55u)) {
        compression = leading - 55u; // 1..6.
    }
    uint2 numerator = qcm_thin_width_shift_right_jam(magnitude, compression);
    if ((numerator.y >= 0x01000000u)) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint rounded_word = qcm_cached_rational_rn_word(numerator, 24u, false);
    uint artificial_exponent = (rounded_word >> 23u) & 255u;
    uint expected_exponent = leading - compression + 103u;
    if (((artificial_exponent < expected_exponent) ||
        (artificial_exponent > expected_exponent + 1u))) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint carry = artificial_exponent - expected_exponent;
    int rounded_exponent = unbiased_exponent + int(carry);
    if ((rounded_exponent >= 128)) {
        // Original RN overflow is infinity; the finite producer rejects it.
        return qcm_ThinWidthPrimitiveWord_make(sign_word | 0x7f800000u, false);
    }
    if ((rounded_exponent < -126)) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    // Only the already gated nonnegative encoded exponent is converted to uint.
    return qcm_ThinWidthPrimitiveWord_make(
        sign_word | (uint(rounded_exponent + 127) << 23u) |
            (rounded_word & 0x007fffffu), true);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_mul_rn_ftz_word(uint left_word, uint right_word) {
    qcm_ThinWidthDecodedWord left_value = qcm_thin_width_decode_finite_word(left_word);
    qcm_ThinWidthDecodedWord right_value = qcm_thin_width_decode_finite_word(right_word);
    if ((!left_value.valid || !right_value.valid)) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint sign_word = left_value.sign_word ^ right_value.sign_word;
    if (((left_value.mantissa == 0u) || (right_value.mantissa == 0u))) {
        return qcm_ThinWidthPrimitiveWord_make(sign_word, true);
    }
    uint2 product = qcm_cached_mul32x24(left_value.mantissa, right_value.mantissa);
    int binary_scale = left_value.exponent + right_value.exponent - 46;
    return qcm_thin_width_pack_rn_ftz_word(product, binary_scale, sign_word);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_merge_terms(uint2 left_magnitude, int left_exponent, uint left_sign, uint2 right_magnitude, int right_exponent, uint right_sign) {
    // Both inputs are nonzero, have leading bit60, and no bits above60.
    // Only the scalar ADD and fixed width-FMA call this helper.
    if (((left_magnitude.y < 0x10000000u) ||
        (left_magnitude.y >= 0x20000000u) ||
        (right_magnitude.y < 0x10000000u) ||
        (right_magnitude.y >= 0x20000000u) ||
        (left_exponent < -128) || (left_exponent > 127) ||
        (right_exponent < -128) || (right_exponent > 127))) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint2 left_aligned = left_magnitude;
    uint2 right_aligned = right_magnitude;
    int common_exponent = left_exponent;
    if ((left_exponent > right_exponent)) {
        // The difference is proven nonnegative before its uint conversion.
        right_aligned = qcm_thin_width_shift_right_jam(
            right_magnitude, uint(left_exponent - right_exponent));
    } else if ((right_exponent > left_exponent)) {
        left_aligned = qcm_thin_width_shift_right_jam(
            left_magnitude, uint(right_exponent - left_exponent));
        common_exponent = right_exponent;
    }
    uint2 merged = (uint2)0;
    uint merged_sign = (uint)0;
    if ((left_sign == right_sign)) {
        merged = qcm_cached_u64_add(left_aligned, right_aligned);
        merged_sign = left_sign;
    } else if ((qcm_cached_u64_ge(left_aligned, right_aligned))) {
        merged = qcm_cached_u64_sub(left_aligned, right_aligned);
        merged_sign = left_sign;
    } else {
        merged = qcm_cached_u64_sub(right_aligned, left_aligned);
        merged_sign = right_sign;
    }
    if (((merged.x | merged.y) == 0u)) {
        // Exact nonzero opposite-sign cancellation under RN is +0.
        return qcm_ThinWidthPrimitiveWord_make(0u, true);
    }
    return qcm_thin_width_pack_rn_ftz_word(
        merged, common_exponent - 60, merged_sign);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_one_minus_rn_ftz_word(uint effective_word) {
    qcm_ThinWidthDecodedWord effective_value = qcm_thin_width_decode_finite_word(effective_word);
    if ((!effective_value.valid)) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    if ((effective_value.mantissa == 0u)) {
        return qcm_ThinWidthPrimitiveWord_make(0x3f800000u, true);
    }
    uint2 one_magnitude = uint2(0u, 0x10000000u);
    uint2 effective_magnitude = uint2(0u, effective_value.mantissa << 5u);
    return qcm_thin_width_merge_terms(
        one_magnitude, 0, 0u,
        effective_magnitude, effective_value.exponent,
        effective_value.sign_word ^ 0x80000000u);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_alpha_word(uint q_word) {
    qcm_ThinWidthDecodedWord q_value = qcm_thin_width_decode_finite_word(q_word);
    if ((!q_value.valid)) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint floor_word = 0x3cf5c28fu;
    if (((q_value.sign_word != 0u) || (q_value.mantissa == 0u))) {
        return qcm_ThinWidthPrimitiveWord_make(floor_word, true);
    }
    // Positive finite normal encodings have the same order as their values.
    return qcm_ThinWidthPrimitiveWord_make(max(q_word, floor_word), true);
}

qcm_ThinWidthPrimitiveWord qcm_thin_width_fma_rn_ftz_word(uint width_word, uint p_word) {
    qcm_ThinWidthDecodedWord width_value = qcm_thin_width_decode_finite_word(width_word);
    qcm_ThinWidthDecodedWord p_value = qcm_thin_width_decode_finite_word(p_word);
    if ((!width_value.valid || !p_value.valid ||
        (p_value.sign_word != 0u) || (p_value.mantissa == 0u))) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    if ((width_value.mantissa == 0u)) {
        return qcm_ThinWidthPrimitiveWord_make(p_word, true);
    }
    // Exact coefficient 0x3ec074eb = 0x00c074eb * 2^-25.
    // No multiply rounding occurs before the subsequent addition.
    uint2 product = qcm_cached_mul32x24(width_value.mantissa, 0x00c074ebu);
    uint product_leading = qcm_thin_width_pair_leading(product); // 46 or47.
    if (((product_leading < 46u) || (product_leading > 47u))) {
        return qcm_ThinWidthPrimitiveWord_make(0u, false);
    }
    uint normalization_shift = 60u - product_leading; // 13 or14.
    uint2 shifted_low = qcm_cached_u32_shift_pair(product.x, normalization_shift);
    uint2 product_magnitude = uint2(shifted_low.x, shifted_low.y | (product.y << normalization_shift));
    int product_exponent = width_value.exponent - 48 + int(product_leading);
    uint2 p_magnitude = uint2(0u, p_value.mantissa << 5u);
    return qcm_thin_width_merge_terms(
        product_magnitude, product_exponent, width_value.sign_word,
        p_magnitude, p_value.exponent, 0u);
}

qcm_ThinWidthWordResult qcm_thin_width_prefix_word(qcm_ThinWidthWordInput input_value) {
    qcm_ThinWidthWordResult result = (qcm_ThinWidthWordResult)0;
    // Only the final success assignment qualifies the returned numeric tuple.
    if ((!input_value.provided)) {
        result.issues = qcm_thin_width_issue_missing;
        return result;
    }
    if ((!input_value.semantic_qualified)) {
        result.issues = qcm_thin_width_issue_qualification;
        return result;
    }
    qcm_ThinWidthDecodedWord scale_value = qcm_thin_width_decode_finite_word(input_value.selected_scale_word);
    if ((!scale_value.valid)) {
        result.issues = qcm_thin_width_issue_scale_input;
        return result;
    }
    qcm_ThinWidthDecodedWord filtered_value = qcm_thin_width_decode_finite_word(input_value.filtered_smoothness_word);
    if ((!filtered_value.valid)) {
        result.issues = qcm_thin_width_issue_filtered_input;
        return result;
    }
    qcm_ThinWidthDecodedWord width_value = qcm_thin_width_decode_finite_word(input_value.width_word);
    if ((!width_value.valid)) {
        result.issues = qcm_thin_width_issue_width_input;
        return result;
    }

    qcm_ThinWidthPrimitiveWord effective_value = qcm_thin_width_mul_rn_ftz_word(
        input_value.selected_scale_word, input_value.filtered_smoothness_word);
    result.effective_word = effective_value.word;
    if ((!effective_value.valid)) {
        result.issues = qcm_thin_width_issue_effective;
        return result;
    }
    qcm_ThinWidthPrimitiveWord q_value = qcm_thin_width_one_minus_rn_ftz_word(result.effective_word);
    result.q_word = q_value.word;
    if ((!q_value.valid)) {
        result.issues = qcm_thin_width_issue_q;
        return result;
    }
    qcm_ThinWidthPrimitiveWord alpha_value = qcm_thin_width_alpha_word(result.q_word);
    result.alpha_word = alpha_value.word;
    if ((!alpha_value.valid)) {
        result.issues = qcm_thin_width_issue_alpha;
        return result;
    }
    qcm_ThinWidthPrimitiveWord alpha2_value = qcm_thin_width_mul_rn_ftz_word(
        result.alpha_word, result.alpha_word);
    result.alpha2_word = alpha2_value.word;
    if ((!alpha2_value.valid)) {
        result.issues = qcm_thin_width_issue_alpha2;
        return result;
    }
    qcm_ThinWidthPrimitiveWord alpha4_value = qcm_thin_width_mul_rn_ftz_word(
        result.alpha2_word, result.alpha2_word);
    result.alpha4_word = alpha4_value.word;
    if ((!alpha4_value.valid)) {
        result.issues = qcm_thin_width_issue_alpha4;
        return result;
    }

    result.p_word = qcm_cached_power07489_word(result.alpha4_word);
    // Proven derived path range; retain the invariant as an explicit failure.
    if (((result.p_word < 267468320u) || (result.p_word >= 0x70000000u))) {
        result.issues = qcm_thin_width_issue_power;
        return result;
    }
    qcm_ThinWidthPrimitiveWord denominator_value = qcm_thin_width_fma_rn_ftz_word(
        input_value.width_word, result.p_word);
    result.d_word = denominator_value.word;
    if ((!denominator_value.valid)) {
        result.issues = qcm_thin_width_issue_denominator;
        return result;
    }
    if ((((result.d_word & 0x80000000u) != 0u) &&
        (result.d_word < 0xfef311c3u))) {
        // Original signed nsw bound; do not extend it by cached wrapping.
        result.issues = qcm_thin_width_issue_nsw;
        return result;
    }
    result.r_word = 0x7ef311c2u - result.d_word;
    if ((((result.r_word >> 23u) & 255u) == 255u)) {
        result.issues = qcm_thin_width_issue_reciprocal;
        return result;
    }
    qcm_ThinWidthPrimitiveWord factor_value = qcm_thin_width_mul_rn_ftz_word(result.p_word, result.r_word);
    result.factor_word = factor_value.word;
    if ((!factor_value.valid)) {
        result.issues = qcm_thin_width_issue_factor;
        return result;
    }
    result.success = true;
    return result;
}