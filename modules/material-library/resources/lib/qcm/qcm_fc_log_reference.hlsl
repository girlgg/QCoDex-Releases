// FC strict normative Log reference with explicit zero and failure tags.
// Own PS fcf825b8 F2806..2832. Float-fast/native equivalence is not asserted.
static const uint qcm_fc_lr_MISSING = 1u;
static const uint qcm_fc_lr_QUALIFICATION = 2u;
static const uint qcm_fc_lr_NONFINITE = 4u;
static const uint qcm_fc_lr_DOMAIN = 8u;
static const uint qcm_fc_lr_FINITE = 0u;
static const uint qcm_fc_lr_NEGATIVE_INFINITY = 1u;
static const uint qcm_fc_lr_POSITIVE_INFINITY = 2u;
static const uint qcm_fc_lr_INVALID = 3u;
struct qcm_FcLogReferenceValue { float value; uint tag; uint issues; };
qcm_FcLogReferenceValue qcm_FcLogReferenceValue_make(float value, uint tag, uint issues) { qcm_FcLogReferenceValue result_struct = {value, tag, issues}; return result_struct; }struct qcm_FcLogReferenceRGB { float3 value; uint computed; uint issues; };bool qcm_fc_lr_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
uint qcm_fc_lr_gate(uint provided, uint qualified, uint origin) {
    uint i = 0u;
    if ((provided != 1u)) { i = i | qcm_fc_lr_MISSING; }
    if ((qualified != 1u || origin != 1u)) { i = i | qcm_fc_lr_QUALIFICATION; }
    return i;
}
qcm_FcLogReferenceValue qcm_fc_lr_log(float x) {
    if ((!qcm_fc_lr_finite(x))) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_NONFINITE); }
    if ((x < 0.0)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_DOMAIN); }
    if ((x == 0.0)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_NEGATIVE_INFINITY,0u); }
    precise float y = log2(x);
    if ((!qcm_fc_lr_finite(y))) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_NONFINITE); }
    return qcm_FcLogReferenceValue_make(y,qcm_fc_lr_FINITE,0u);
}
qcm_FcLogReferenceValue qcm_fc_lr_multiply(qcm_FcLogReferenceValue a, float e, bool log_on_left) {
    if ((a.issues != 0u)) { return a; }
    if ((!qcm_fc_lr_finite(e))) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_NONFINITE); }
    if ((a.tag == qcm_fc_lr_NEGATIVE_INFINITY)) {
        if ((e == 0.0)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_DOMAIN); }
        if ((e > 0.0)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_NEGATIVE_INFINITY,0u); }
        return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_POSITIVE_INFINITY,0u);
    }
    if ((a.tag != qcm_fc_lr_FINITE)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_DOMAIN); }
    float y = (float)0;
    if ((log_on_left)) { y = a.value * e; } else { y = e * a.value; }
    if ((!qcm_fc_lr_finite(y))) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_NONFINITE); }
    return qcm_FcLogReferenceValue_make(y,qcm_fc_lr_FINITE,0u);
}
qcm_FcLogReferenceValue qcm_fc_lr_exp(qcm_FcLogReferenceValue a) {
    if ((a.issues != 0u)) { return a; }
    if ((a.tag == qcm_fc_lr_NEGATIVE_INFINITY)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_FINITE,0u); }
    if ((a.tag != qcm_fc_lr_FINITE)) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_DOMAIN); }
    precise float y = exp2(a.value);
    if ((!qcm_fc_lr_finite(y))) { return qcm_FcLogReferenceValue_make(0.0,qcm_fc_lr_INVALID,qcm_fc_lr_NONFINITE); }
    return qcm_FcLogReferenceValue_make(y,qcm_fc_lr_FINITE,0u);
}
qcm_FcLogReferenceRGB qcm_fc_lr_chain(float3 x, float exponent, uint provided, uint qualified, uint origin) {
    qcm_FcLogReferenceRGB r = (qcm_FcLogReferenceRGB)0;
    r.issues = qcm_fc_lr_gate(provided,qualified,origin);
    if ((r.issues != 0u)) { return r; }
    // Every channel operation retained, including values later overwritten by bit22clear.
    qcm_FcLogReferenceValue v2176 = qcm_fc_lr_log(x.x);
    qcm_FcLogReferenceValue v2177 = qcm_fc_lr_log(x.y);
    qcm_FcLogReferenceValue v2178 = qcm_fc_lr_log(x.z);
    qcm_FcLogReferenceValue v2179 = qcm_fc_lr_multiply(v2176,exponent,false);
    qcm_FcLogReferenceValue v2180 = qcm_fc_lr_multiply(v2177,exponent,false);
    qcm_FcLogReferenceValue v2181 = qcm_fc_lr_multiply(v2178,exponent,true);
    qcm_FcLogReferenceValue v2182 = qcm_fc_lr_exp(v2179);
    qcm_FcLogReferenceValue v2183 = qcm_fc_lr_exp(v2180);
    qcm_FcLogReferenceValue v2184 = qcm_fc_lr_exp(v2181);
    r.issues = v2182.issues | v2183.issues | v2184.issues;
    if ((r.issues != 0u)) { return r; }
    precise float v2185 = max(v2182.value,0.0);
    precise float v2186 = max(v2183.value,0.0);
    precise float v2187 = max(v2184.value,0.0);
    r.value = float3(v2185, v2186, v2187); r.computed = 1u;
    return r;
}
