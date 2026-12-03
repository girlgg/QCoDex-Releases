// Ordered native curve/local/response operations. This finite IEEE projection
// does not recover the original driver's fast division or fast-math behaviour.
// requires: qcm_map_layers, qcm_layer_color
struct qcm_curve_scalar { bool supported; float value; };
struct qcm_curve_state { float sum; float base_curve; };
struct qcm_curve_response { float presence; float retro; };
qcm_curve_scalar qcm_curve_scalar_make(bool supported, float value) {
    qcm_curve_scalar result = {supported, value}; return result;
}
qcm_curve_state qcm_curve_state_make(float sum, float base_curve) {
    qcm_curve_state result = {sum, base_curve}; return result;
}
qcm_curve_response qcm_curve_response_make(float presence, float retro) {
    qcm_curve_response result = {presence, retro}; return result;
}
bool qcm_curve_finite(float value) { return (asuint(value) & 0x7f800000u) != 0x7f800000u; }
float qcm_curve_saturate_bits(uint code) {
    uint exponent = code & 0x7f800000u;
    if (exponent == 0x7f800000u) {
        if ((code & 0x007fffffu) != 0u || (code & 0x80000000u) != 0u) return 0.0;
        return 1.0;
    }
    return clamp(asfloat(code), 0.0, 1.0);
}
qcm_curve_scalar qcm_curve_quotient_saturate(float numerator, float denominator) {
    if (!qcm_curve_finite(numerator) || !qcm_curve_finite(denominator)) return qcm_curve_scalar_make(false, 0.0);
    if (denominator == 0.0) {
        if (numerator == 0.0) return qcm_curve_scalar_make(true, 0.0);
        bool negative = ((asuint(numerator) ^ asuint(denominator)) & 0x80000000u) != 0u;
        return qcm_curve_scalar_make(true, negative ? 0.0 : 1.0);
    }
    return qcm_curve_scalar_make(true, clamp(numerator / denominator, 0.0, 1.0));
}
qcm_curve_scalar qcm_curve_fit(uint execution, uint shape, float sample_r) {
    float a = f16tof32((shape << 4u) & 32752u), b = f16tof32((shape >> 7u) & 32752u);
    if (!qcm_curve_finite(a) || !qcm_curve_finite(b) || !qcm_curve_finite(sample_r)) return qcm_curve_scalar_make(false, 0.0);
    float endpoint = (execution & 32u) != 0u ? 0.0 : 1.0;
    if ((execution & 6u) == 6u) {
        precise float shifted = endpoint - sample_r;
        precise float phase_product = shifted * asfloat(0x40c90fdbu);
        precise float phase = phase_product + asfloat(0x3fc90fdbu);
        precise float sine = sin(phase);
        precise float amplitude = sine * a;
        precise float fitted = amplitude + b;
        return qcm_curve_scalar_make(true, qcm_curve_saturate_bits(asuint(fitted)));
    }
    precise float half_a = a * 0.5;
    precise float edge_difference = 0.5 - endpoint;
    precise float edge_width = 0.5 - abs(edge_difference);
    precise float half_width = min(half_a, edge_width);
    precise float shifted_sample = sample_r - endpoint;
    precise float numerator = shifted_sample + half_width;
    precise float denominator = half_width * 2.0;
    qcm_curve_scalar quotient = qcm_curve_quotient_saturate(numerator, denominator);
    if (!quotient.supported) return quotient;
    bool bipolar = (execution & 2u) != 0u;
    float scale = bipolar ? 4.0 : 1.0, complement_scale = bipolar ? 1.0 : 0.0;
    precise float first = quotient.value * scale;
    precise float second = quotient.value * complement_scale;
    precise float complement = 1.0 - second;
    precise float shaped = first * complement;
    precise float signed_bits = float(asint(shaped));
    precise float shifted_bits = signed_bits - 1065292416.0;
    precise float exponent_product = shifted_bits * b;
    precise float fitted_bits = exponent_product + 1065292416.0;
    // Preserve the native fptosi capability boundary before the actual cast.
    if (!qcm_curve_finite(fitted_bits) || fitted_bits < -2147483648.0 || fitted_bits >= 2147483648.0)
        return qcm_curve_scalar_make(false, 0.0);
    return qcm_curve_scalar_make(true, qcm_curve_saturate_bits(asuint(int(fitted_bits))));
}
// State-producing ordinals run this before EXEC13/body activation. The omitted
// base OBJECT_POSITION-plane producer remains a separate unavailable capability.
qcm_curve_state qcm_curve_state_step(qcm_curve_state state, uint execution,
    float curve, uint ordinal, uint4 operands) {
    precise float value = curve;
    float base = state.base_curve;
    if (ordinal == 0u) base = value;
    else if ((execution & 2048u) != 0u) {
        float gain = f16tof32(operands.z & 65535u), scale = f16tof32(operands.z >> 16u);
        float final_gain = f16tof32(operands.y >> 16u);
        precise float consumed_base = scale * state.base_curve;
        precise float complement = 1.0 - consumed_base;
        precise float weighted_curve = gain * value;
        precise float product = weighted_curve * complement;
        value = product * final_gain;
    }
    return qcm_curve_state_make(clamp(value + state.sum, 0.0, 1.0), base);
}
float qcm_curve_weight(qcm_curve_state state, float curve, uint execution,
    uint ordinal, uint4 operands, float gate, float selected_color) {
    precise float value = curve;
    if (ordinal > 0u && (execution & 2048u) != 0u) {
        precise float consumed_base = f16tof32(operands.z >> 16u) * state.base_curve;
        precise float complement = 1.0 - consumed_base;
        precise float weighted_curve = f16tof32(operands.z & 65535u) * value;
        precise float product = weighted_curve * complement;
        value = product * f16tof32(operands.y >> 16u);
    }
    precise float next_sum = clamp(value + state.sum, 0.0, 1.0);
    float chosen = (execution & 8u) != 0u ? next_sum : value;
    precise float raw_weight = gate * selected_color;
    return (execution & 1u) != 0u ? chosen * raw_weight : raw_weight;
}
qcm_map_layer qcm_curve_local_fold(qcm_map_layer previous, qcm_map_layer current,
    uint flags, float weight, uint ordinal) {
    if (ordinal == 0u) return current;
    if (weight < asfloat(0x3b808081u)) return previous;
    return qcm_map_layer_blend(previous, current, flags, weight);
}
// NoScreen/NoSideColour consumes presence and retro, without latent Side RGB,
// local MFP or native MRT carriers.
qcm_curve_response qcm_curve_response_local(uint flags, uint execution, uint shape, float t78_b) {
    float retro = 0.0;
    if ((flags & 262144u) != 0u) {
        float source_blue = (flags & 16777216u) != 0u ? 1.0 : t78_b;
        retro = source_blue * f16tof32(((shape >> 22u) << 5u) & 65535u);
    }
    return qcm_curve_response_make((execution & 131072u) != 0u ? 1.0 : 0.0, retro);
}
qcm_curve_response qcm_curve_response_fold(qcm_curve_response previous, qcm_curve_response current,
    uint flags, float weight, uint ordinal) {
    if (ordinal == 0u) return current;
    if (weight < asfloat(0x3b808081u)) return previous;
    qcm_curve_response result = previous;
    if ((flags & 3u) == 0u) {
        float color_weight = (flags & 128u) != 0u ? weight : 0.0;
        result.presence = previous.presence + color_weight * (current.presence - previous.presence);
    }
    uint aux = (flags >> 2u) & 3u;
    float retro_weight = (flags & 262144u) != 0u ? weight : 0.0;
    if (aux == 0u) result.retro = previous.retro + retro_weight * (current.retro - previous.retro);
    else if (aux == 1u || aux == 2u) result.retro = previous.retro + retro_weight * current.retro;
    return result;
}
