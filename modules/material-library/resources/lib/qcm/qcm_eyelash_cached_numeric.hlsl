// requires: qcm_cached_numeric
// Exact c1-linked original-cache local WORD reference, finite h in [0,1].
// Main PS c1aac951...364d158, SSA9430..9439; original SM120 type1
// 23750 -> 23d50/23d60 -> 23dd0 -> 23ef0 -> 23f40. Three separately
// rounded FFMA.FTZ operations are retained. Primitive semantics are supported
// by official PTX/runtime-input compiler correspondence, not GPU measurement.
// No texture, uniform, frame default, lighting or stage binding is declared.
// The caller supplies already-produced native input-expression and frame-h
// words. This does not reconstruct derivatives, cb3[7].y/z, or the preceding
// native FADD/MUFU/FFMA chain. Other h domains are explicitly unsupported.
// All arithmetic uses uint words/pairs; no numeric float/int cast, WGSL mad,
// original-input clamp or collapsed coefficient/bias expression is introduced.

static const uint qcm_EYELASH_CACHED_ISSUE_H_DOMAIN = 1u;

struct qcm_EyelashCachedNumericResult {
    uint value_word;
    uint issues;
};
qcm_EyelashCachedNumericResult qcm_EyelashCachedNumericResult_make(uint value_word, uint issues) { qcm_EyelashCachedNumericResult result_struct = {value_word, issues}; return result_struct; }// Internal exact value*2^shift, shift0..45; complete result is below2^63.
uint2 qcm_eyelash_cached_u32_shift_pair(uint value, uint shift) {
    if ((shift == 0u)) {
        return uint2(value, 0u);
    }
    if ((shift < 32u)) {
        return uint2(value << shift, value >> (32u - shift));
    }
    return uint2(0u, value << (shift - 32u));
}

// Internal exact low32(value>>shift), shift0..48; quotient fits uint.
uint qcm_eyelash_cached_u64_shr_low(uint2 value, uint shift) {
    if ((shift == 0u)) {
        return value.x;
    }
    if ((shift < 32u)) {
        return (value.x >> shift) | (value.y << (32u - shift));
    }
    return value.y >> (shift - 32u);
}

// Internal bit_index0..47. Neither branch evaluates a shift by32.
uint qcm_eyelash_cached_u64_bit(uint2 value, uint bit_index) {
    if ((bit_index < 32u)) {
        return (value.x >> bit_index) & 1u;
    }
    return (value.y >> (bit_index - 32u)) & 1u;
}

// Internal low-bit_count sticky predicate, bit_count0..47.
bool qcm_eyelash_cached_u64_low_nonzero(uint2 value, uint bit_count) {
    if ((bit_count == 0u)) {
        return false;
    }
    if ((bit_count < 32u)) {
        return (value.x & ((1u << bit_count) - 1u)) != 0u;
    }
    if ((bit_count == 32u)) {
        return value.x != 0u;
    }
    return (value.x != 0u) ||
        ((value.y & ((1u << (bit_count - 32u)) - 1u)) != 0u);
}

// RNE(value/2^shift); internal shift1..48 and retained result<=2^24 before
// the possible one-unit rounding increment. The guard/sticky bits are exact.
uint qcm_eyelash_cached_u64_rn_quotient(uint2 value, uint shift) {
    uint retained = qcm_eyelash_cached_u64_shr_low(value, shift);
    uint round_bit = qcm_eyelash_cached_u64_bit(value, shift - 1u);
    bool sticky = qcm_eyelash_cached_u64_low_nonzero(value, shift - 1u);
    if (((round_bit != 0u) && (sticky || ((retained & 1u) != 0u)))) {
        retained = retained + 1u;
    }
    return retained;
}

// Once-rounded F32 word for signed numerator/2^denominator_shift. Internal
// numerator<2^63, shift0..45, and exact result is zero or finite normal.
// Leading index<=62, rounding shift<=39, biased exponent1..254. This extends
// no generic arbitrary-F32 API: the following c1 stage bounds are required.
uint qcm_eyelash_cached_rational_rn_word(uint2 numerator, uint denominator_shift, bool negative) {
    if (((numerator.x | numerator.y) == 0u)) {
        // Original RN opposite-sign exact cancellation, or converted +0.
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
        significant = qcm_eyelash_cached_u64_rn_quotient(numerator, leading - 23u);
        if ((significant == 0x01000000u)) {
            significant = significant >> 1u;
            leading = leading + 1u;
        }
    }
    uint sign_word = select(negative, 0x80000000u, 0u);
    uint exponent_word = (leading + 127u - denominator_shift) << 23u;
    return sign_word | exponent_word | (significant & 0x007fffffu);
}

// c1 native23d50: FFMA.RN.FTZ(-4,h,5), independently rounded. Caller has
// checked h_magnitude in[0,1]. For h<=2^-24 the RN result is exactly5 (the
// half-ULP tie has an even retained significant). FTZ subnormal h is included.
uint qcm_eyelash_cached_frame_coefficient_word(uint h_magnitude) {
    if ((h_magnitude <= 0x33800000u)) {
        return 0x40a00000u;
    }
    uint exponent = (h_magnitude >> 23u) & 0xffu;
    uint significant = 0x00800000u | (h_magnitude & 0x007fffffu);
    uint denominator_shift = 148u - exponent;
    uint2 five = qcm_eyelash_cached_u32_shift_pair(5u, denominator_shift);
    uint2 numerator = qcm_cached_u64_sub(five, uint2(significant, 0u));
    return qcm_eyelash_cached_rational_rn_word(numerator, denominator_shift, false);
}

// c1 native23d60: FFMA.RN.FTZ(B,h,-B), B=4261169664, word0x4f7dfc4a,
// exact value0x00fdfc4a*2^8. This rounding precedes the final affine rounding.
uint qcm_eyelash_cached_frame_bias_word(uint h_magnitude) {
    uint exponent = (h_magnitude >> 23u) & 0xffu;
    if ((exponent <= 101u)) {
        // B*h is strictly less than half B's ULP. Subnormal FTZ and both
        // signed zeros produce the same exact original -B word.
        return 0xcf7dfc4au;
    }
    uint significant = 0x00800000u | (h_magnitude & 0x007fffffu);
    uint2 product = qcm_cached_mul32x24(significant, 0x00fdfc4au);
    if ((exponent < 111u)) {
        // E102..110: |bias| stays in unbiased31 bin. B's significant is even:
        // RNE(M_B-P/2^s)=M_B-RNE(P/2^s), including ties, with s40..48.
        uint decrement = qcm_eyelash_cached_u64_rn_quotient(product, 150u - exponent);
        uint rounded_significant = 0x00fdfc4au - decrement;
        return 0xcf000000u | (rounded_significant & 0x007fffffu);
    }
    // E111..127: denominator15..31, scaled B<2^63 and scaled B>=product.
    // h=1 cancels to +0; every nonzero bias magnitude>=B*2^-24, hence normal.
    uint denominator_shift = 142u - exponent;
    uint2 scaled_bias = qcm_eyelash_cached_u32_shift_pair(4261169664u, denominator_shift);
    uint2 numerator = qcm_cached_u64_sub(scaled_bias, product);
    return qcm_eyelash_cached_rational_rn_word(numerator, denominator_shift, true);
}

// c1 native23dd0: FFMA.RN.FTZ(coefficient,q,bias). q is the already-native
// I2FP.F32.S32 input_word result, |q|<=2^31. Coefficient normal[1,5], bias
// +0 or negative normal; exact dyadic numerator<2^56, denominator21..23.
// Every nonzero result>=2^-23 and finite, making result/input FTZ identity
// within this guarded stage domain. The q conversion itself is word-based.
uint qcm_eyelash_cached_frame_affine_word(uint input_word, uint coefficient_word, uint bias_word) {
    uint coefficient_exponent = (coefficient_word >> 23u) & 0xffu;
    uint coefficient_significant = 0x00800000u | (coefficient_word & 0x007fffffu);
    uint denominator_shift = 150u - coefficient_exponent;
    bool q_negative = (input_word & 0x80000000u) != 0u;
    uint q_magnitude = qcm_cached_i2fp_quantized_magnitude(input_word);
    uint2 product = qcm_cached_mul32x24(q_magnitude, coefficient_significant);
    uint2 bias = ((uint2)(0u));
    if (((bias_word & 0x7fffffffu) != 0u)) {
        uint bias_exponent = (bias_word >> 23u) & 0xffu;
        uint bias_significant = 0x00800000u | (bias_word & 0x007fffffu);
        uint bias_shift = bias_exponent + denominator_shift - 150u;
        bias = qcm_eyelash_cached_u32_shift_pair(bias_significant, bias_shift);
    }
    uint2 numerator = (uint2)0;
    bool negative = (bool)0;
    if ((q_negative)) {
        numerator = qcm_cached_u64_add(product, bias);
        negative = true;
    } else if ((qcm_cached_u64_ge(product, bias))) {
        numerator = qcm_cached_u64_sub(product, bias);
        negative = false;
    } else {
        numerator = qcm_cached_u64_sub(bias, product);
        negative = true;
    }
    return qcm_eyelash_cached_rational_rn_word(numerator, denominator_shift, negative);
}

// Public guarded c1 frame%9437->9439 local WORD reference. input_word is the
// already-produced native1-Nv F32 word, reinterpreted as signed32 by original
// %9433. Every uint input word is supported, including exceptional F32 words:
// this is signed-word conversion, not conversion of that F32 numerical value.
// h_word is the already-produced native frame%9427 word, explicitly authored
// finite[0,1] (either signed zero accepted). No original cb range is inferred.
// issues!=0 means value_word is an INVALID placeholder; caller must reject
// it. This guard neither clamps h nor selects a neutral/fixed-kernel fallback.
qcm_EyelashCachedNumericResult qcm_eyelash_cached_frame_factor_word(uint input_word, uint h_word) {
    uint magnitude = h_word & 0x7fffffffu;
    bool negative_nonzero = ((h_word & 0x80000000u) != 0u) && (magnitude != 0u);
    if ((negative_nonzero || (magnitude > 0x3f800000u))) {
        return qcm_EyelashCachedNumericResult_make(0u, qcm_EYELASH_CACHED_ISSUE_H_DOMAIN);
    }
    uint coefficient = qcm_eyelash_cached_frame_coefficient_word(magnitude);
    uint bias = qcm_eyelash_cached_frame_bias_word(magnitude);
    uint affine = qcm_eyelash_cached_frame_affine_word(input_word, coefficient, bias);
    uint integer_word = qcm_cached_f2i_rzi_ftz_word(affine);
    return qcm_EyelashCachedNumericResult_make(qcm_cached_add_zero_ftz_sat_word(integer_word), 0u);
}