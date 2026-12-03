// Registered private own PS582 strict extended-real Log-zero reference, source246.
// requires: qcm_ps582_own_emission, qcm_ps582_rain
// Original DXBC58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// Compose unchanged177 and unchanged237; no entries/resources/derivatives/registration.
// DXIL Log(+/-0) == -infinity is represented by an integer tag, never a WGSL Inf.
// This specifies the strict source/reference interpretation, not native fast-math behavior.

static const uint qcm_ps582_rain_log_NEGATIVE_INFINITY = 1u;
struct qcm_ps582_rain_log_State {
    uint issues; uint computed; uint log_executed;
    uint log5010_tag; uint half5011_tag; uint lod5012_tag;
    uint branch5013;
};
// Only the actual original signed-zero Log input belongs to this semantic leaf.
// Zero tag0 is unproduced/unsupported and cannot become a successful branch value.
uint qcm_ps582_rain_log_zero_tag(float v) {
    if (((asuint(v) & 0x7fffffffu) != 0u)) { return 0u; }
    return qcm_ps582_rain_log_NEGATIVE_INFINITY;
}
uint qcm_ps582_rain_log_half_tag(uint t) {
    // Source5011: a strictly positive finite half times -infinity is -infinity.
    if ((t != qcm_ps582_rain_log_NEGATIVE_INFINITY)) { return 0u; }
    return t;
}
uint qcm_ps582_rain_log_plus_nine_tag(uint t) {
    // Source5012: -infinity plus finite9 remains -infinity.
    if ((t != qcm_ps582_rain_log_NEGATIVE_INFINITY)) { return 0u; }
    return t;
}
uint qcm_ps582_rain_log_ult_two(uint t) {
    // Source5013 ult: this domain has no NaN, and -infinity < 2 is true.
    return select(t == qcm_ps582_rain_log_NEGATIVE_INFINITY, 1u, 0u);
}
uint qcm_ps582_rain_log_ogt_one(uint t) {
    // Source5054 ogt: -infinity > 1 is false. Invalid tags return error sentinel2.
    if ((t == qcm_ps582_rain_log_NEGATIVE_INFINITY)) { return 0u; }
    return 2u;
}
uint qcm_ps582_rain_log_state_issues(qcm_ps582_rain_log_State l, uint bit2_active) {
    uint i = l.issues;
    if ((l.computed != 1u)) { i = i | qcm_ps582_e_UPSTREAM; }
    if ((i != 0u)) { return i; }
    if ((bit2_active > 1u || l.log_executed != bit2_active)) { return qcm_ps582_e_DOMAIN; }
    if ((bit2_active == 0u)) { return 0u; }
    if ((l.log5010_tag != qcm_ps582_rain_log_NEGATIVE_INFINITY
        || l.half5011_tag != qcm_ps582_rain_log_NEGATIVE_INFINITY
        || l.lod5012_tag != qcm_ps582_rain_log_NEGATIVE_INFINITY
        || l.branch5013 != 1u)) { return qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; }
    return 0u;
}
qcm_ps582_rain_log_State qcm_ps582_rain_log_produce(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_DropPrelude d, qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_rain_log_State r = (qcm_ps582_rain_log_State)0;
    r.issues = p.issues | d.issues;
    if ((p.computed != 1u || d.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    uint expected_bit2 = select(p.enabled == 1u && (p.flags4939 & 2u) != 0u, 1u, 0u);
    if ((d.bit2_active != expected_bit2)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    if ((d.bit2_active == 0u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_e_gate(same_source_scope);
    if ((r.issues != 0u)) { return r; }
    if ((d.log_pending != 1u)) { r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UPSTREAM; return r; }
    if ((!qcm_ps582_e_finite(p.gradient4985) || !qcm_ps582_e_finite(d.gradient5007)
        || !qcm_ps582_e_finite(d.log_argument5009))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Existing237 has executed5007/5008/5009 and the finite scene649.y qualification.
    // Validate the signed-zero source domain; do not recompute those arithmetic statements.
    if (((asuint(p.gradient4985) & 0x7fffffffu) != 0u
        || (asuint(d.gradient5007) & 0x7fffffffu) != 0u)) {
        r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; return r;
    }
    uint v5010 = qcm_ps582_rain_log_zero_tag(d.log_argument5009); // F6086 DXIL Log table.
    if ((v5010 == 0u)) { r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; return r; }
    uint v5011 = qcm_ps582_rain_log_half_tag(v5010); // F6087 source *0.5.
    uint v5012 = qcm_ps582_rain_log_plus_nine_tag(v5011); // F6088 source +9.
    if ((v5011 == 0u || v5012 == 0u)) { r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; return r; }
    uint v5013 = qcm_ps582_rain_log_ult_two(v5012); // F6089 before the original sample branch.
    r.log5010_tag = v5010; r.half5011_tag = v5011; r.lod5012_tag = v5012;
    r.branch5013 = v5013; r.log_executed = 1u; r.computed = 1u; return r;
}

qcm_ps582_rain_Request qcm_ps582_rain_log_request(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_DropPrelude d, qcm_ps582_rain_log_State l) {
    qcm_ps582_rain_Request r = (qcm_ps582_rain_Request)0;
    r.issues = p.issues | d.issues | l.issues;
    if ((p.computed != 1u || d.computed != 1u || l.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.issues = qcm_ps582_rain_log_state_issues(l, d.bit2_active);
    if ((r.issues != 0u)) { return r; }
    if ((d.bit2_active != 1u)) { r.computed = 1u; return r; }
    // No external branch/LOD endpoint. A valid strict tag has branch5013 == 1.
    if ((l.branch5013 != 1u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5015 = p.uv4981.x * d.negative5005; // %5015, F6093
    if ((!qcm_ps582_e_finite(v5015))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5016 = mad(p.uv4981.y, d.direction5003.y, v5015); // %5016, F6094
    if ((!qcm_ps582_e_finite(v5016))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5017 = d.direction5003.y * p.uv4981.x; // %5017, F6095
    if ((!qcm_ps582_e_finite(v5017))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5018 = mad(p.uv4981.y, d.direction5003.x, v5017); // %5018, F6096
    if ((!qcm_ps582_e_finite(v5018))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5019 = frac(v5018); // %5019, F6097
    if ((!qcm_ps582_e_finite(v5019))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5020 = frac(v5016); // %5020, F6098
    if ((!qcm_ps582_e_finite(v5020))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.uv = float2(v5019, v5020);
    r.ddx = float2(d.gradient5007, 0.0); r.ddy = r.ddx;
    r.required = 1u; r.computed = 1u; return r;
}
qcm_ps582_rain_Procedural qcm_ps582_rain_log_consume(qcm_ps582_rain_Plane p,
    qcm_ps582_rain_DropPrelude d, qcm_ps582_rain_Request q,
    qcm_ps582_rain_log_State l, qcm_ps582_e_Scalar mask4933,
    qcm_ps582_e_Vec4 sample5022, qcm_ps582_e_Vec2 scene646_zw,
    qcm_ps582_e_Gate same_sample_log_scope) {
    qcm_ps582_rain_Procedural r = (qcm_ps582_rain_Procedural)0;
    r.issues = p.issues | d.issues | q.issues | l.issues;
    if ((p.computed != 1u || d.computed != 1u || q.computed != 1u || l.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.issues = qcm_ps582_rain_log_state_issues(l, d.bit2_active);
    if ((r.issues != 0u)) { return r; }
    // Consume only the strict derived request; external processed cuts stay in237.
    if ((q.qualified_cut != 0u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((d.bit2_active != 1u)) {
        if ((q.required != 0u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
        r.computed = 1u; return r;
    }
    if ((q.required != 1u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    r.issues = qcm_ps582_rain_scalar(mask4933) | qcm_ps582_rain_vec4(sample5022)
        | qcm_ps582_rain_vec2(scene646_zw) | qcm_ps582_e_gate(same_sample_log_scope);
    if ((r.issues != 0u)) { return r; }
    if ((mask4933.value <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5028 = scene646_zw.value.y + sample5022.value.w; // %5028, F6106
    if ((!qcm_ps582_e_finite(v5028))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5029 = frac(v5028); // %5029, F6107
    if ((!qcm_ps582_e_finite(v5029))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5031 = v5029 + 1.0; // %5031, F6109
    if ((!qcm_ps582_e_finite(v5031))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5032 = select(v5029 < d.phase4994, v5031, v5029); // %5032, F6110
    if ((!qcm_ps582_e_finite(v5032))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5033 = v5032 - d.phase4994; // %5033, F6111
    if ((!qcm_ps582_e_finite(v5033))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5034 = v5033 / mask4933.value; // %5034, F6112
    if ((!qcm_ps582_e_finite(v5034))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5035 = clamp(v5034, 0.0, 1.0); // %5035, F6113
    if ((!qcm_ps582_e_finite(v5035))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5036 = v5035 * 2.0; // %5036, F6114
    if ((!qcm_ps582_e_finite(v5036))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5037 = 3.0 - v5036; // %5037, F6115
    if ((!qcm_ps582_e_finite(v5037))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5038 = v5035 * v5035; // %5038, F6116
    if ((!qcm_ps582_e_finite(v5038))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5039 = v5038 * v5037; // %5039, F6117
    if ((!qcm_ps582_e_finite(v5039))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Independent second Log domain, even if scene646.z or the output amount is zero.
    if ((v5039 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v5041 = log2(v5039); // %5041, F6119
    if ((!qcm_ps582_e_finite(v5041))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5042 = v5041 * scene646_zw.value.x; // %5042, F6120
    if ((!qcm_ps582_e_finite(v5042))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5043 = exp2(v5042); // %5043, F6121
    if ((!qcm_ps582_e_finite(v5043))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5044 = 1.0 - v5043; // %5044, F6122
    if ((!qcm_ps582_e_finite(v5044))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5045 = v5044 * sample5022.value.z; // %5045, F6123
    if ((!qcm_ps582_e_finite(v5045))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5046 = sample5022.value.x * 2.0; // %5046, F6124
    if ((!qcm_ps582_e_finite(v5046))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5047 = sample5022.value.y * 2.0; // %5047, F6125
    if ((!qcm_ps582_e_finite(v5047))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5048 = v5046 + -1.0; // %5048, F6126
    if ((!qcm_ps582_e_finite(v5048))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5049 = v5047 + -1.0; // %5049, F6127
    if ((!qcm_ps582_e_finite(v5049))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5050 = dot(float2(v5048, v5049), float2(v5048, v5049)); // %5050, F6128
    if ((!qcm_ps582_e_finite(v5050))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5051 = 1.0 - v5050; // %5051, F6129
    if ((!qcm_ps582_e_finite(v5051))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5052 = clamp(v5051, 0.0, 1.0); // %5052, F6130
    if ((!qcm_ps582_e_finite(v5052))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5053 = sqrt(v5052); // %5053, F6131
    if ((!qcm_ps582_e_finite(v5053))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // %5054, F6132: ordered greater-than is evaluated here, after original5053.
    uint v5054 = qcm_ps582_rain_log_ogt_one(l.lod5012_tag);
    if ((v5054 != 0u)) { r.issues = qcm_ps582_e_DOMAIN | qcm_ps582_e_UNSUPPORTED; return r; }
    // Strict NEGATIVE_INFINITY makes the original5055 predecessor unreachable.
    // Consequently5056/5057/5058 are not evaluated and phi5060 selects5045.
    precise float a5060 = v5045;
    precise float v5061 = v5048 * d.direction5003.y; // %5061, F6143
    if ((!qcm_ps582_e_finite(v5061))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5062 = mad(d.negative5005, v5049, v5061); // %5062, F6144
    if ((!qcm_ps582_e_finite(v5062))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5063 = v5048 * d.direction5003.x; // %5063, F6145
    if ((!qcm_ps582_e_finite(v5063))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5064 = mad(d.direction5003.y, v5049, v5063); // %5064, F6146
    if ((!qcm_ps582_e_finite(v5064))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5065 = abs(v5053); // %5065, F6147
    if ((!qcm_ps582_e_finite(v5065))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    float3 n5081 = (float3)0;
    if ((p.x_axis4973 == 1u)) {
    precise float v5067 = v5065 * p.normal4854.x; // %5067, F6151
    if ((!qcm_ps582_e_finite(v5067))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5068 = v5062 + p.normal4854.y; // %5068, F6152
    if ((!qcm_ps582_e_finite(v5068))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5069 = v5064 + p.normal4854.z; // %5069, F6153
    if ((!qcm_ps582_e_finite(v5069))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5067, v5068, v5069);
    } else if ((p.y_axis4975 == 1u)) {
    precise float v5072 = p.normal4854.x - v5062; // %5072, F6160
    if ((!qcm_ps582_e_finite(v5072))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5073 = v5065 * p.normal4854.y; // %5073, F6161
    if ((!qcm_ps582_e_finite(v5073))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5074 = v5064 + p.normal4854.z; // %5074, F6162
    if ((!qcm_ps582_e_finite(v5074))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5072, v5073, v5074);
    } else {
    precise float v5076 = v5062 + p.normal4854.x; // %5076, F6166
    if ((!qcm_ps582_e_finite(v5076))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5077 = v5064 + p.normal4854.y; // %5077, F6167
    if ((!qcm_ps582_e_finite(v5077))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v5078 = v5065 * p.normal4854.z; // %5078, F6168
    if ((!qcm_ps582_e_finite(v5078))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        n5081 = float3(v5076, v5077, v5078);
    }
    r.intensity = a5060; r.normal = n5081; r.computed = 1u; return r;
}

