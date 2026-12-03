// Original PS7af cached SM120 numerical reference, compiler-backed static
// inference. This is not an original GPU measurement or whole-DXIL profile.
// Only the three fixed affine bit kernels below are covered. The caller owns
// the original preceding input-expression arithmetic; no input clamp is added.
// No floating arithmetic, float/integer numeric casts, hardware mad, or native
// 64-bit integers are used. Word interfaces preserve exceptional output bits.

// Pair representation is (low32, high32). Internal operands obey the fixed
// kernel bounds: q magnitude <= 2^31, coefficient mantissa < 2^24, denominator
// shift in {21,22,24}, and every exact numerator magnitude < 2^56.
bool qcm_cached_u64_ge(uint2 a, uint2 b) {
    return (a.y > b.y) || ((a.y == b.y) && (a.x >= b.x));
}

// Contract: the exact unsigned sum fits 64 bits.
uint2 qcm_cached_u64_add(uint2 a, uint2 b) {
    uint lo = a.x + b.x;
    uint carry = select(lo < a.x, 1u, 0u);
    return uint2(lo, a.y + b.y + carry);
}

// Contract: a >= b. Unsigned low-word wrap is the intended borrow operation.
uint2 qcm_cached_u64_sub(uint2 a, uint2 b) {
    uint borrow = select(a.x < b.x, 1u, 0u);
    return uint2(a.x - b.x, a.y - b.y - borrow);
}

// Contract: a <= 2^31, b < 2^24. Each 16-bit partial product and middle sum
// fits uint; the assembled pair is the exact unsigned product.
uint2 qcm_cached_mul32x24(uint a, uint b) {
    uint a0 = a & 0xffffu;
    uint a1 = a >> 16u;
    uint b0 = b & 0xffffu;
    uint b1 = b >> 16u;
    uint p00 = a0 * b0;
    uint p01 = a0 * b1;
    uint p10 = a1 * b0;
    uint p11 = a1 * b1;
    uint middle = (p00 >> 16u) + (p01 & 0xffffu) + (p10 & 0xffffu);
    uint lo = (p00 & 0xffffu) | ((middle & 0xffffu) << 16u);
    uint hi = p11 + (p01 >> 16u) + (p10 >> 16u) + (middle >> 16u);
    return uint2(lo, hi);
}

// Contract: 1 <= shift <= 31. The fixed calls use 21, 22, and 24.
uint2 qcm_cached_u32_shift_pair(uint value, uint shift) {
    return uint2(value << shift, value >> (32u - shift));
}

// Original I2FP.F32.S32: interpret input_word as signed32, round its magnitude
// to 24 significant bits, ties-to-even, then recover the exact integer value
// represented by that float. It can be 2^31 for either sign; no int cast occurs.
uint qcm_cached_i2fp_quantized_magnitude(uint input_word) {
    bool negative = (input_word & 0x80000000u) != 0u;
    uint magnitude = select(negative, 0u - input_word, input_word);
    if ((magnitude == 0u)) {
        return 0u;
    }
    uint leading = 31u - (31u - uint(firstbithigh(magnitude)));
    if ((leading <= 23u)) {
        return magnitude;
    }
    uint shift = leading - 23u;
    uint significant = magnitude >> shift;
    uint remainder = magnitude & ((1u << shift) - 1u);
    uint halfway = 1u << (shift - 1u);
    if (((remainder > halfway) ||
        ((remainder == halfway) && ((significant & 1u) != 0u)))) {
        significant = significant + 1u;
    }
    return significant << shift;
}

// Contract: 0 <= numerator < 2^56, denominator_shift in {21,22,24}.
// The exact nonzero value is >= 2^-24 and < 2^35, so its once-rounded float
// cannot be subnormal or infinite. Original FMA input/result FTZ is therefore
// identity in this fixed-affine domain, rather than an omitted approximation.
uint qcm_cached_rational_rn_word(uint2 numerator, uint denominator_shift, bool negative) {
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
        // shift is 1..32; the separate branch avoids any shift by 32.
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

// Internal fixed-affine FMA reference. coefficient_mantissa / 2^shift is
// the exact positive original F32 coefficient; bias_magnitude is an exact
// original integer-valued F32 bias. Only the three fixed callers are covered.
uint qcm_cached_affine_rn_word(uint input_word, uint coefficient_mantissa, uint denominator_shift, uint bias_magnitude, bool bias_negative) {
    bool q_negative = (input_word & 0x80000000u) != 0u;
    uint q_magnitude = qcm_cached_i2fp_quantized_magnitude(input_word);
    uint2 product = qcm_cached_mul32x24(q_magnitude, coefficient_mantissa);
    uint2 bias = qcm_cached_u32_shift_pair(bias_magnitude, denominator_shift);
    uint2 numerator = (uint2)0;
    bool negative = (bool)0;
    if ((q_negative == bias_negative)) {
        numerator = qcm_cached_u64_add(product, bias);
        negative = q_negative;
    } else if ((qcm_cached_u64_ge(product, bias))) {
        numerator = qcm_cached_u64_sub(product, bias);
        negative = q_negative;
    } else {
        numerator = qcm_cached_u64_sub(bias, product);
        negative = bias_negative;
    }
    return qcm_cached_rational_rn_word(numerator, denominator_shift, negative);
}

// Original F2I.FTZ.TRUNC.NTZ profile, inferred from unknown-runtime PTX9.0
// cvt.rzi.ftz.s32.float directly lowering to the same native form. Return signed
// integer result bits, not a floating numeric conversion. NaN -> 0; signed
// range saturation is a primitive rule, not a clamp of the original input.
uint qcm_cached_f2i_rzi_ftz_word(uint value_word) {
    bool negative = (value_word & 0x80000000u) != 0u;
    uint exponent = (value_word >> 23u) & 0xffu;
    uint fraction = value_word & 0x007fffffu;
    if (((exponent == 255u) && (fraction != 0u))) {
        return 0u;
    }
    if ((exponent < 127u)) {
        // Includes FTZ subnormal inputs, both zeros, and normal |value| < 1.
        return 0u;
    }
    if ((exponent >= 158u)) {
        // +/- infinity and |value| >= 2^31. Positive INTMAX stays an integer
        // word; float(INTMAX) would round up and is not a valid interior bound.
        return select(negative, 0x80000000u, 0x7fffffffu);
    }
    uint significant = 0x00800000u | fraction;
    uint magnitude = (uint)0;
    if ((exponent <= 150u)) {
        magnitude = significant >> (150u - exponent);
    } else {
        magnitude = significant << (exponent - 150u);
    }
    return select(negative, 0u - magnitude, magnitude);
}

// Original FADD.RN.FTZ.SAT(+0, reinterpret_f32(integer_word)), expressed in
// bits. FTZ signed zeros plus +0 round to +0; NaN SAT -> +0. Normal positive
// addition by +0 is exact. This function is used only where original SAT exists.
uint qcm_cached_add_zero_ftz_sat_word(uint value_word) {
    uint exponent = (value_word >> 23u) & 0xffu;
    uint fraction = value_word & 0x007fffffu;
    if (((exponent == 0u) ||
        ((exponent == 255u) && (fraction != 0u)) ||
        ((value_word & 0x80000000u) != 0u))) {
        return 0u;
    }
    if ((value_word >= 0x3f800000u)) {
        return 0x3f800000u;
    }
    return value_word;
}

// Original PS14507..14515 /14497..14506, coefficient F32 0x40a00000,
// bias F32 0xcf7dfc4a. Original affine+F2I+reinterpret+FADD.SAT only; the
// caller separately supplies .9999899864-abs(view-dot) or 1-light-dot.
uint qcm_cached_power5_word(uint input_word) {
    uint affine = qcm_cached_affine_rn_word(
        input_word, 0x00a00000u, 21u, 4261169664u, true);
    return qcm_cached_add_zero_ftz_sat_word(qcm_cached_f2i_rzi_ftz_word(affine));
}

// Original PS14816..14824, coefficient F32 0x4059999a,
// bias F32 0xcf18642d (-2556701952).
// The caller separately supplies the original 1-abs(dot) expression.
uint qcm_cached_fresnel3p4_word(uint input_word) {
    uint affine = qcm_cached_affine_rn_word(
        input_word, 0x00d9999au, 22u, 2556701952u, true);
    return qcm_cached_add_zero_ftz_sat_word(qcm_cached_f2i_rzi_ftz_word(affine));
}

// Original PS14803..14808, coefficient F32 0x3f3fb98c, bias F32 0x4d7f13e2.
// No final SAT exists here. The integer result word is already the original
// reinterpreted-float word, including exceptional words outside ordinary inputs.
uint qcm_cached_power07489_word(uint input_word) {
    uint affine = qcm_cached_affine_rn_word(
        input_word, 0x00bfb98cu, 24u, 267468320u, false);
    return qcm_cached_f2i_rzi_ftz_word(affine);
}

// Thin bitcast wrappers do not restore preceding native arithmetic or prove
// later backend preservation of exceptional float values. Word APIs are exact.
float qcm_cached_power5(float input_expression) {
    return asfloat(qcm_cached_power5_word(asuint(input_expression)));
}

float qcm_cached_fresnel3p4(float input_expression) {
    return asfloat(qcm_cached_fresnel3p4_word(asuint(input_expression)));
}

float qcm_cached_power07489(float input_expression) {
    return asfloat(qcm_cached_power07489_word(asuint(input_expression)));
}