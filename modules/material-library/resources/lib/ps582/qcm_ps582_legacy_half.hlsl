// Registered private restricted normative LegacyF32ToF16 RTZ integer producer, source260.
// requires: qcm_ps582_own_emission
// Depends on unchanged qcm_ps582_e_Gate/gate/issues; no resources or entry point.
// D3D floating conversion reference, not captured native opcode130 equivalence.
// Only actual signed zero or |input| in [2^-14,65504] is consumable on success.

static const uint qcm_ps582_half_NORMAL_RTZ = 1u;

struct qcm_ps582_half_Context {
    // Original operation node supplied by the same private source caller.
    uint source_node;
    qcm_ps582_e_Gate source_gate;
};
qcm_ps582_half_Context qcm_ps582_half_Context_make(uint source_node, qcm_ps582_e_Gate source_gate) { qcm_ps582_half_Context result_struct = {source_node, source_gate}; return result_struct; }
struct qcm_ps582_half_Result {
    uint issues;
    uint computed;
    uint input_word;
    uint result_word;
    uint reference_profile;
    qcm_ps582_half_Context context;
};

qcm_ps582_half_Result qcm_ps582_half_produce_word(uint input_word,
    qcm_ps582_half_Context context) {
    qcm_ps582_half_Result r = (qcm_ps582_half_Result)0;
    r.input_word = input_word;
    r.context = context;
    r.reference_profile = qcm_ps582_half_NORMAL_RTZ;
    r.issues = qcm_ps582_e_gate(context.source_gate);
    uint magnitude = input_word & 0x7fffffffu;
    uint exponent = (magnitude >> 23u) & 255u;
    if ((exponent == 255u)) {
        r.issues = r.issues | qcm_ps582_e_NONFINITE;
        return r;
    }
    if ((magnitude != 0u
        && (magnitude < 0x38800000u || magnitude > 0x477fe000u))) {
        r.issues = r.issues | qcm_ps582_e_DOMAIN;
        return r;
    }
    if ((r.issues != 0u)) { return r; }
    uint sign_word = (input_word >> 16u) & 0x8000u;
    if ((magnitude == 0u)) {
        r.result_word = sign_word;
        r.computed = 1u;
        return r;
    }
    // Admission proves exponent113..142; output exponent1..30, high16 zero.
    uint mantissa = magnitude & 0x007fffffu;
    uint half_exponent = exponent - 112u;
    r.result_word = sign_word | (half_exponent << 10u) | (mantissa >> 13u);
    r.computed = 1u;
    return r;
}
