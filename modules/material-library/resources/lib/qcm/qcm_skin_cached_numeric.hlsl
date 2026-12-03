// requires: qcm_cached_numeric
// Exact f586-linked original-cache local reference: SM120 compiler-backed
// static inference, not original GPU measurement or a whole-shader profile.
// Requires qcm_cached_numeric. That frozen library is not modified here.
// This library owns no texture, uniform, stage input, frame default or lighting.
// The caller owns the original preceding F32 input expressions and, for the
// variable Fresnel, supplies an explicitly authored finite h in [0,1]. Original
// cb3[7].y/z -> h arithmetic and native runtime h values are not restored here.
// All local arithmetic below uses uint words/pairs: no numeric float/int cast,
// WGSL hardware mad, input clamp, or coefficient collapsed before rounding.

static const uint qcm_SKIN_CACHED_ISSUE_H_DOMAIN = 1u;

struct qcm_SkinCachedNumericResult {
    uint value_word;
    uint issues;
};
qcm_SkinCachedNumericResult qcm_SkinCachedNumericResult_make(uint value_word, uint issues) { qcm_SkinCachedNumericResult result_struct = {value_word, issues}; return result_struct; }// Exact unsigned value*2^shift. Internal calls have 0<=shift<=45 and their
// complete result <2^63; the upper branch does not discard a nonzero high bit.
uint2 qcm_skin_cached_u32_shift_pair(uint value, uint shift) {
    if ((shift == 0u)) {
        return uint2(value, 0u);
    }
    if ((shift < 32u)) {
        return uint2(value << shift, value >> (32u - shift));
    }
    return uint2(0u, value << (shift - 32u));
}

// Exact low32 of value>>shift. Internal quotient fits uint, 0<=shift<=48.
uint qcm_skin_cached_u64_shr_low(uint2 value, uint shift) {
    if ((shift == 0u)) {
        return value.x;
    }
    if ((shift < 32u)) {
        return (value.x >> shift) | (value.y << (32u - shift));
    }
    return value.y >> (shift - 32u);
}

// Internal bit_index is 0..47; no evaluated shift reaches32.
uint qcm_skin_cached_u64_bit(uint2 value, uint bit_index) {
    if ((bit_index < 32u)) {
        return (value.x >> bit_index) & 1u;
    }
    return (value.y >> (bit_index - 32u)) & 1u;
}

// True precisely when one of the low bit_count bits is set, bit_count0..47.
bool qcm_skin_cached_u64_low_nonzero(uint2 value, uint bit_count) {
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

// RNE of the exact unsigned quotient value/2^shift. Internal shift1..48,
// retained result <=2^24 before one possible rounding increment.
uint qcm_skin_cached_u64_rn_quotient(uint2 value, uint shift) {
    uint retained = qcm_skin_cached_u64_shr_low(value, shift);
    uint round_bit = qcm_skin_cached_u64_bit(value, shift - 1u);
    bool sticky = qcm_skin_cached_u64_low_nonzero(value, shift - 1u);
    if (((round_bit != 0u) && (sticky || ((retained & 1u) != 0u)))) {
        retained = retained + 1u;
    }
    return retained;
}

// Once-rounded word for exact signed numerator/2^denominator_shift.
// Only the proved internal domains are accepted: numerator<2^63, denominator
// shift0..45, result zero or normal finite. Leading index<=62, retained-round
// shift<=39, and 1<=leading+127-denominator_shift<=254. These are mathematical
// caller invariants, not a generic arbitrary F32/FMA primitive or an extension
// of the frozen qcm_cached_rational_rn_word's narrower fixed-kernel contract.
uint qcm_skin_cached_rational_rn_word(uint2 numerator, uint denominator_shift, bool negative) {
    if (((numerator.x | numerator.y) == 0u)) {
        // Every zero here is original RN exact opposite-sign cancellation,
        // or integer conversion zero: original result is +0.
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
        significant = qcm_skin_cached_u64_rn_quotient(numerator, leading - 23u);
        if ((significant == 0x01000000u)) {
            significant = significant >> 1u;
            leading = leading + 1u;
        }
    }
    uint sign_word = select(negative, 0x80000000u, 0u);
    uint exponent_word = (leading + 127u - denominator_shift) << 23u;
    return sign_word | exponent_word | (significant & 0x007fffffu);
}

// Domain-checked h_magnitude is an F32 magnitude word in [0,1]. Both signed
// zeros have this same magnitude. Original FFMA.RN.FTZ(-4,h,5), independently
// rounded before its downstream use. Subnormal h input FTZ is explicit via
// the exact small-h branch; for every h<=2^-24 this RN result is exactly5.
uint qcm_skin_cached_fresnel_coefficient_word(uint h_magnitude) {
    if ((h_magnitude <= 0x33800000u)) {
        return 0x40a00000u;
    }
    uint exponent = (h_magnitude >> 23u) & 0xffu;
    uint significant = 0x00800000u | (h_magnitude & 0x007fffffu);
    uint denominator_shift = 148u - exponent;
    uint2 five = qcm_skin_cached_u32_shift_pair(5u, denominator_shift);
    uint2 numerator = qcm_cached_u64_sub(five, uint2(significant, 0u));
    return qcm_skin_cached_rational_rn_word(numerator, denominator_shift, false);
}

// Original FFMA.RN.FTZ(4261169664,h,-4261169664), separately rounded.
// B=0x00fdfc4a*2^8 is the exact original positive F32 word0x4f7dfc4a.
// Tiny normal/subnormal h changes the exact value by less than half B's ULP;
// FTZ subnormals and both signed zeros therefore yield the original -B word.
uint qcm_skin_cached_fresnel_bias_word(uint h_magnitude) {
    uint exponent = (h_magnitude >> 23u) & 0xffu;
    if ((exponent <= 101u)) {
        return 0xcf7dfc4au;
    }
    uint significant = 0x00800000u | (h_magnitude & 0x007fffffu);
    uint2 product = qcm_cached_mul32x24(significant, 0x00fdfc4au);
    if ((exponent < 111u)) {
        // h<2^-16 keeps |bias| in the original unbiased31 bin. B's significant
        // integer is even, so RNE(M_B-P/2^s)=M_B-RNE(P/2^s), including ties.
        // s40..48 and rounded decrement<=256; exponent/fraction stay normal.
        uint decrement = qcm_skin_cached_u64_rn_quotient(product, 150u - exponent);
        uint rounded_significant = 0x00fdfc4au - decrement;
        return 0xcf000000u | (rounded_significant & 0x007fffffu);
    }
    // h exponents111..127, k15..31: B*2^k fits below2^63 and is >=P.
    // The h=1 exact cancellation produces +0. Nonzero original bias is at
    // least B*2^-24=253.984...; no result FTZ/subnormal approximation is used.
    uint denominator_shift = 142u - exponent;
    uint2 scaled_bias = qcm_skin_cached_u32_shift_pair(4261169664u, denominator_shift);
    uint2 numerator = qcm_cached_u64_sub(scaled_bias, product);
    return qcm_skin_cached_rational_rn_word(numerator, denominator_shift, true);
}

// Final separately rounded FFMA.RN.FTZ(coef,q,bias). Internal coef is normal
// in[1,5], bias is +0 or a normal negative result of the preceding bias FFMA.
// q is the original signed-word I2FP RN value, |q|<=2^31. This exact dyadic
// numerator fits below2^56 and the denominator shift is21..23; every nonzero
// result is >=2^-23 and finite. FTZ is consequently identity in this domain.
uint qcm_skin_cached_fresnel_affine_word(uint input_word, uint coefficient_word, uint bias_word) {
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
        // bias_exponent134..158, k21..23: exact alignment shift5..31.
        uint bias_shift = bias_exponent + denominator_shift - 150u;
        bias = qcm_skin_cached_u32_shift_pair(bias_significant, bias_shift);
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
    return qcm_skin_cached_rational_rn_word(numerator, denominator_shift, negative);
}

// Public original f586 variable-Fresnel WORD reference. Source PS11380..11397
// (frame-authored h), 11500..11508/12020..12031/13472..13483 (material h).
// The two coef/bias FFMA roundings and the final affine FFMA are all retained.
// input_word is the already-computed original input-expression float bits and
// has the full signed reinterpretation domain. h_word must encode finite[0,1]
// (either signed zero is accepted). Invalid h is NOT clamped: issues mask0x1 means
// value_word0 is an invalid placeholder and the caller MUST reject its payload.
// h=0 reduces exactly to pow5; h=.4 must still follow this original sequence
// rather than be replaced by a fixed3.4 coefficient/bias real-arithmetic guess.
qcm_SkinCachedNumericResult qcm_skin_cached_fresnel_word(uint input_word, uint h_word) {
    uint magnitude = h_word & 0x7fffffffu;
    bool negative_nonzero = ((h_word & 0x80000000u) != 0u) && (magnitude != 0u);
    if ((negative_nonzero || (magnitude > 0x3f800000u))) {
        return qcm_SkinCachedNumericResult_make(0u, qcm_SKIN_CACHED_ISSUE_H_DOMAIN);
    }
    uint coefficient_word = qcm_skin_cached_fresnel_coefficient_word(magnitude);
    uint bias_word = qcm_skin_cached_fresnel_bias_word(magnitude);
    uint affine_word = qcm_skin_cached_fresnel_affine_word(input_word, coefficient_word, bias_word);
    uint integer_word = qcm_cached_f2i_rzi_ftz_word(affine_word);
    return qcm_SkinCachedNumericResult_make(qcm_cached_add_zero_ftz_sat_word(integer_word), 0u);
}

// Public original PS12877..12884 / native type1 29bb0 ->29be0 ->29bf0 only.
// This is I2FP.RN.S32(input_word) ->F2I.FTZ.TRUNC.NTZ ->reinterpret ->+0 SAT,
// with no affine stage. I2FP's rounded integer magnitude is re-encoded exactly
// into its original F32 word before F2I. No input-expression/normal is supplied
// or clamped, and this cannot be replaced by saturate(the original input).
uint qcm_skin_cached_unit_roundtrip_word(uint input_word) {
    bool negative = (input_word & 0x80000000u) != 0u;
    uint magnitude = qcm_cached_i2fp_quantized_magnitude(input_word);
    uint q_word = qcm_skin_cached_rational_rn_word(uint2(magnitude, 0u), 0u, negative);
    return qcm_cached_add_zero_ftz_sat_word(qcm_cached_f2i_rzi_ftz_word(q_word));
}