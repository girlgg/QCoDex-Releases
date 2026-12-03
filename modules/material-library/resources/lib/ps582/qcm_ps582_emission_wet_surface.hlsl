// Private registered own PS582 finite source-order material leaf.
// requires: qcm_ps582_own_emission, qcm_ps582_emission_wet
// Source: immutable material-ps582-own-emission-wet-surface-next196; source-order arithmetic is ported to HLSL.
// Original native runtime/descriptor/quad and final RT remain unverified.

struct qcm_ps582_ws_Record {
    // One actual t23space1 record index2847, not the 344-byte material record.
    uint flags60; uint descriptor_colour64; uint descriptor_normal68;
    uint descriptor_extra248; uint packed188; uint packed204;
    float3 axis48; float4 matrix112; float3 tint160;
    float3 basis176; float3 basis192; float4 colour208;
    float4 colour224; float2 scalar240; float mfp252;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_ws_Record qcm_ps582_ws_Record_make(uint flags60, uint descriptor_colour64, uint descriptor_normal68, uint descriptor_extra248, uint packed188, uint packed204, float3 axis48, float4 matrix112, float3 tint160, float3 basis176, float3 basis192, float4 colour208, float4 colour224, float2 scalar240, float mfp252, qcm_ps582_e_Gate gate) { qcm_ps582_ws_Record result_struct = {flags60, descriptor_colour64, descriptor_normal68, descriptor_extra248, packed188, packed204, axis48, matrix112, tint160, basis176, basis192, colour208, colour224, scalar240, mfp252, gate}; return result_struct; }
struct qcm_ps582_ws_Plan {
    uint issues; uint computed; uint flags60;
    uint descriptor_colour; uint descriptor_normal; uint descriptor_extra;
    float2 uv; float2 dx; float2 dy;
};
struct qcm_ps582_ws_Sample {
    // Actual sampleGrad result with independent typed view/sampler/quad qualification.
    float4 value; uint descriptor; uint sampler_index;
    float2 uv; float2 dx; float2 dy; qcm_ps582_e_Gate gate;
};
qcm_ps582_ws_Sample qcm_ps582_ws_Sample_make(float4 value, uint descriptor, uint sampler_index, float2 uv, float2 dx, float2 dy, qcm_ps582_e_Gate gate) { qcm_ps582_ws_Sample result_struct = {value, descriptor, sampler_index, uv, dx, dy, gate}; return result_struct; }
struct qcm_ps582_ws_Colour {
    uint issues; uint computed; float3 sample3115; float scalar3126;
};
struct qcm_ps582_ws_Normal {
    uint issues; uint computed; float4 sample3130;
    float scalar3145; float2 xy3150;
};
struct qcm_ps582_ws_WordLeaf { uint issues; uint computed; float value; };
struct qcm_ps582_ws_Carry {
    // These are exact own loop phis, not freely substituted material BRDF fields.
    float3 mfp2829; float scalar2832; float scalar2834; float scalar2835;
    float3 values2836; float scalar2839; float scalar2840;
    float scalar2841; float scalar2842; qcm_ps582_e_Gate gate;
};
qcm_ps582_ws_Carry qcm_ps582_ws_Carry_make(float3 mfp2829, float scalar2832, float scalar2834, float scalar2835, float3 values2836, float scalar2839, float scalar2840, float scalar2841, float scalar2842, qcm_ps582_e_Gate gate) { qcm_ps582_ws_Carry result_struct = {mfp2829, scalar2832, scalar2834, scalar2835, values2836, scalar2839, scalar2840, scalar2841, scalar2842, gate}; return result_struct; }
struct qcm_ps582_ws_Result {
    uint issues; uint computed;
    // Independent unblended intermediates for the subsequent own186 E target.
    float3 colour3236; float scalar3239; float3 tint3240; float3 normal3294;
    // Every updated live carry from this prefix, including fields not consumed by E.
    float3 normal3303; float3 colour3315; float scalar3320;
    float3 values3322; float scalar3328; float3 mfp3368; float coverage3372;
    float scalar3375; float scalar3378; float scalar3395; float scalar3397; float scalar3398;
};

// Call only for the actual3108 branch, after own186 geometry/UV/mask/weight success.
qcm_ps582_ws_Plan qcm_ps582_ws_sample_plan(qcm_ps582_w_Profile p, qcm_ps582_w_Weight w,
    qcm_ps582_w_Uvs uv, qcm_ps582_ws_Record record) {
    qcm_ps582_ws_Plan r = (qcm_ps582_ws_Plan)0;
    r.issues = p.issues | w.issues | uv.issues | qcm_ps582_e_gate(record.gate);
    if ((p.computed != 1u || w.computed != 1u || uv.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u || w.flags60 != record.flags60)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    if ((!qcm_ps582_e_finite2(uv.uv3032) || !qcm_ps582_e_finite2(uv.dx3037) || !qcm_ps582_e_finite2(uv.dy3041))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.flags60 = record.flags60;
    r.descriptor_colour = record.descriptor_colour64;
    r.descriptor_normal = record.descriptor_normal68;
    r.descriptor_extra = record.descriptor_extra248;
    r.uv = uv.uv3032; r.dx = uv.dx3037; r.dy = uv.dy3041;
    r.computed = 1u; return r;
}
// Metadata only; caller must additionally prove original typed view/address/Grad context.
uint qcm_ps582_ws_sample_issues(qcm_ps582_ws_Plan plan, qcm_ps582_ws_Sample sample_value,
    uint descriptor, uint sampler_index) {
    uint i = plan.issues | qcm_ps582_e_gate(sample_value.gate);
    if ((plan.computed != 1u)) { i = i | qcm_ps582_e_UPSTREAM; }
    if ((!qcm_ps582_e_finite2(sample_value.uv) || !qcm_ps582_e_finite2(sample_value.dx) || !qcm_ps582_e_finite2(sample_value.dy))) { i = i | qcm_ps582_e_NONFINITE; }
    if ((sample_value.descriptor != descriptor || sample_value.sampler_index != sampler_index
        || !all(sample_value.uv == plan.uv) || !all(sample_value.dx == plan.dx) || !all(sample_value.dy == plan.dy))) { i = i | qcm_ps582_e_PROFILE; }
    return i;
}

// Sample colour once using plan.descriptor_colour/s9/Grad, then this predecode.
qcm_ps582_ws_Colour qcm_ps582_ws_colour_predecode(qcm_ps582_ws_Plan plan, qcm_ps582_ws_Record record,
    qcm_ps582_ws_Sample sample_value) {
    qcm_ps582_ws_Colour r = (qcm_ps582_ws_Colour)0;
    r.issues = qcm_ps582_ws_sample_issues(plan, sample_value, plan.descriptor_colour, 9u) | qcm_ps582_e_gate(record.gate);
    if ((r.issues != 0u)) { return r; }
    if ((record.flags60 != plan.flags60 || record.descriptor_colour64 != plan.descriptor_colour)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    if ((!qcm_ps582_e_finite4(sample_value.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }

    uint v3119 = record.packed188 & 255u; // %3119
    precise float v3120 = float(v3119); // %3120
    uint v3121 = record.packed188 >> 8u; // %3121
    uint v3122 = v3121 & 255u; // %3122
    precise float v3123 = float(v3122); // %3123
    precise float v3124 = sample_value.value.w * v3120; // %3124
    if ((!qcm_ps582_e_finite(v3124))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3125 = v3124 + v3123; // %3125
    if ((!qcm_ps582_e_finite(v3125))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3126 = v3125 * asfloat(0x3b808080u); // %3126
    if ((!qcm_ps582_e_finite(v3126))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.sample3115 = sample_value.value.xyz; r.scalar3126 = v3126;
    r.computed = 1u; return r;
}

// Only after colour_predecode succeeds: sample normal once with s9/Grad, then this.
qcm_ps582_ws_Normal qcm_ps582_ws_normal_predecode(qcm_ps582_ws_Plan plan, qcm_ps582_ws_Record record,
    qcm_ps582_ws_Colour colour, qcm_ps582_ws_Sample sample_value) {
    qcm_ps582_ws_Normal r = (qcm_ps582_ws_Normal)0;
    r.issues = colour.issues | qcm_ps582_ws_sample_issues(plan, sample_value, plan.descriptor_normal, 9u) | qcm_ps582_e_gate(record.gate);
    if ((colour.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((record.flags60 != plan.flags60 || record.descriptor_normal68 != plan.descriptor_normal)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    if ((!qcm_ps582_e_finite4(sample_value.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }

    uint v3134 = record.packed204 & 255u; // %3134
    precise float v3135 = float(v3134); // %3135
    uint v3136 = record.packed204 >> 8u; // %3136
    uint v3137 = v3136 & 255u; // %3137
    precise float v3138 = float(v3137); // %3138
    uint v3139 = record.packed204 >> 16u; // %3139
    uint v3140 = v3139 & 255u; // %3140
    precise float v3141 = float(v3140); // %3141
    precise float v3142 = v3141 * asfloat(0x3b808080u); // %3142
    if ((!qcm_ps582_e_finite(v3142))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3143 = sample_value.value.x * v3135; // %3143
    if ((!qcm_ps582_e_finite(v3143))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3144 = v3143 + v3138; // %3144
    if ((!qcm_ps582_e_finite(v3144))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3145 = v3144 * asfloat(0x3b808080u); // %3145
    if ((!qcm_ps582_e_finite(v3145))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3146 = sample_value.value.y + -0.5; // %3146
    if ((!qcm_ps582_e_finite(v3146))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3147 = sample_value.value.w + -0.5; // %3147
    if ((!qcm_ps582_e_finite(v3147))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3148 = v3146 * v3142; // %3148
    if ((!qcm_ps582_e_finite(v3148))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3149 = v3147 * v3142; // %3149
    if ((!qcm_ps582_e_finite(v3149))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3150 = v3148 + 0.5; // %3150
    if ((!qcm_ps582_e_finite(v3150))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3151 = v3149 + 0.5; // %3151
    if ((!qcm_ps582_e_finite(v3151))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.sample3130 = sample_value.value; r.scalar3145 = v3145; r.xy3150 = float2(v3150, v3151);
    r.computed = 1u; return r;
}

// F3946..3972, three distinct ordered channel invocations in the flag15-set branch.
// Exact arithmetic shift + signed nsw domain. This is not sqrt()/generic reciprocal.
qcm_ps582_ws_WordLeaf qcm_ps582_ws_tint_word(float x) {
    qcm_ps582_ws_WordLeaf r = (qcm_ps582_ws_WordLeaf)0;
    if ((!qcm_ps582_e_finite(x))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    int shifted = asint(x) >> 1u;
    // 1597463174 - shifted <= INT32_MAX. The other bound is always safe.
    if ((shifted < -550020473)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    int seed_word = 1597463174 - shifted;
    precise float seed = asfloat(seed_word);
    if ((!qcm_ps582_e_finite(seed))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float product = seed * x;
    if ((!qcm_ps582_e_finite(product))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float half_seed = seed * 0.5;
    if ((!qcm_ps582_e_finite(half_seed))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float correction_product = half_seed * product;
    if ((!qcm_ps582_e_finite(correction_product))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float correction = 1.5 - correction_product;
    if ((!qcm_ps582_e_finite(correction))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.value = correction * product;
    if ((!qcm_ps582_e_finite(r.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.computed = 1u; return r;
}

// Only after normal_predecode succeeds: sample extra R once using s11/Grad, then this.
// prefix_reload is the actual t42space1 load at inputSig1.x+40, not record.flags60.
// scene27.xy always executes; scene23.x is required only when record.scalar240.x<0.
qcm_ps582_ws_Result qcm_ps582_ws_record_surface(qcm_ps582_ws_Plan plan, qcm_ps582_w_Weight w,
    qcm_ps582_ws_Record record, qcm_ps582_w_State current, qcm_ps582_ws_Carry carry,
    qcm_ps582_ws_Colour colour, qcm_ps582_ws_Normal normal, qcm_ps582_ws_Sample extra,
    qcm_ps582_e_Word prefix_reload, qcm_ps582_e_Vec2 scene27,
    qcm_ps582_e_Scalar scene23) {
    qcm_ps582_ws_Result r = (qcm_ps582_ws_Result)0;
    r.issues = plan.issues | w.issues | current.issues | colour.issues | normal.issues
        | qcm_ps582_e_gate(record.gate) | qcm_ps582_e_gate(carry.gate)
        | qcm_ps582_ws_sample_issues(plan, extra, plan.descriptor_extra, 11u)
        | qcm_ps582_e_gate(prefix_reload.gate) | qcm_ps582_e_gate(scene27.gate);
    if ((plan.computed != 1u || w.computed != 1u || current.computed != 1u || colour.computed != 1u || normal.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u || w.flags60 != record.flags60 || plan.flags60 != record.flags60
        || record.descriptor_colour64 != plan.descriptor_colour || record.descriptor_normal68 != plan.descriptor_normal
        || record.descriptor_extra248 != plan.descriptor_extra)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    if ((!qcm_ps582_e_finite(extra.value.x) || !qcm_ps582_e_finite(w.weight3103)
        || !qcm_ps582_e_finite3(colour.sample3115) || !qcm_ps582_e_finite(colour.scalar3126)
        || !qcm_ps582_e_finite4(normal.sample3130) || !qcm_ps582_e_finite2(normal.xy3150) || !qcm_ps582_e_finite(normal.scalar3145)
        || !qcm_ps582_e_finite3(current.colour) || !qcm_ps582_e_finite3(current.normal) || !qcm_ps582_e_finite(current.coverage_add)
        || !qcm_ps582_e_finite3(carry.mfp2829) || !qcm_ps582_e_finite(carry.scalar2832)
        || !qcm_ps582_e_finite(carry.scalar2834) || !qcm_ps582_e_finite(carry.scalar2835)
        || !qcm_ps582_e_finite3(carry.values2836) || !qcm_ps582_e_finite(carry.scalar2839)
        || !qcm_ps582_e_finite(carry.scalar2840) || !qcm_ps582_e_finite(carry.scalar2841) || !qcm_ps582_e_finite(carry.scalar2842)
        || !qcm_ps582_e_finite3(record.tint160) || !qcm_ps582_e_finite3(record.colour224.xyz)
        || !qcm_ps582_e_finite4(record.matrix112) || !qcm_ps582_e_finite2(record.axis48.xy)
        || !qcm_ps582_e_finite2(record.basis176.xy) || !qcm_ps582_e_finite2(record.basis192.xy)
        || !qcm_ps582_e_finite2(record.scalar240) || !qcm_ps582_e_finite(record.mfp252)
        || !qcm_ps582_e_finite2(scene27.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3115 = colour.sample3115.x; precise float v3116 = colour.sample3115.y; precise float v3117 = colour.sample3115.z;
    precise float v3126 = colour.scalar3126; precise float v3150 = normal.xy3150.x; precise float v3151 = normal.xy3150.y;
    precise float v3155 = extra.value.x;
    float v3236 = (float)0; float v3237 = (float)0; float v3238 = (float)0; float v3239 = (float)0;
    float v3240 = (float)0; float v3241 = (float)0; float v3242 = (float)0;
    if (((record.flags60 & 32768u) != 0u)) {
        if ((!qcm_ps582_e_finite4(record.colour208) || !qcm_ps582_e_finite(record.colour224.w))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        qcm_ps582_ws_WordLeaf red = qcm_ps582_ws_tint_word(v3115);
        if ((red.issues != 0u || red.computed != 1u)) { r.issues = red.issues | qcm_ps582_e_UPSTREAM; return r; }
        qcm_ps582_ws_WordLeaf green = qcm_ps582_ws_tint_word(v3116);
        if ((green.issues != 0u || green.computed != 1u)) { r.issues = green.issues | qcm_ps582_e_UPSTREAM; return r; }
        qcm_ps582_ws_WordLeaf blue = qcm_ps582_ws_tint_word(v3117);
        if ((blue.issues != 0u || blue.computed != 1u)) { r.issues = blue.issues | qcm_ps582_e_UPSTREAM; return r; }

        precise float v3186 = record.colour224.x - record.colour208.x; // %3186
        if ((!qcm_ps582_e_finite(v3186))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3187 = v3186 + red.value; // %3187
        if ((!qcm_ps582_e_finite(v3187))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3188 = record.colour224.y - record.colour208.y; // %3188
        if ((!qcm_ps582_e_finite(v3188))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3189 = v3188 + green.value; // %3189
        if ((!qcm_ps582_e_finite(v3189))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3190 = record.colour224.z - record.colour208.z; // %3190
        if ((!qcm_ps582_e_finite(v3190))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3191 = v3190 + blue.value; // %3191
        if ((!qcm_ps582_e_finite(v3191))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3192 = clamp(v3187, 0.0, 1.0); // %3192
        if ((!qcm_ps582_e_finite(v3192))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3193 = clamp(v3189, 0.0, 1.0); // %3193
        if ((!qcm_ps582_e_finite(v3193))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3194 = clamp(v3191, 0.0, 1.0); // %3194
        if ((!qcm_ps582_e_finite(v3194))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3195 = v3192 * v3192; // %3195
        if ((!qcm_ps582_e_finite(v3195))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3196 = v3193 * v3193; // %3196
        if ((!qcm_ps582_e_finite(v3196))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3197 = v3194 * v3194; // %3197
        if ((!qcm_ps582_e_finite(v3197))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3198 = v3195 - v3115; // %3198
        if ((!qcm_ps582_e_finite(v3198))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3199 = v3196 - v3116; // %3199
        if ((!qcm_ps582_e_finite(v3199))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3200 = v3197 - v3117; // %3200
        if ((!qcm_ps582_e_finite(v3200))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3201 = v3198 * v3155; // %3201
        if ((!qcm_ps582_e_finite(v3201))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3202 = v3199 * v3155; // %3202
        if ((!qcm_ps582_e_finite(v3202))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3203 = v3200 * v3155; // %3203
        if ((!qcm_ps582_e_finite(v3203))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3204 = v3201 + v3115; // %3204
        if ((!qcm_ps582_e_finite(v3204))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3205 = v3202 + v3116; // %3205
        if ((!qcm_ps582_e_finite(v3205))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3206 = v3203 + v3117; // %3206
        if ((!qcm_ps582_e_finite(v3206))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3207 = record.colour224.w - record.colour208.w; // %3207
        if ((!qcm_ps582_e_finite(v3207))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3208 = v3207 + v3126; // %3208
        if ((!qcm_ps582_e_finite(v3208))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3209 = clamp(v3208, 0.0, 1.0); // %3209
        if ((!qcm_ps582_e_finite(v3209))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3210 = v3209 - v3126; // %3210
        if ((!qcm_ps582_e_finite(v3210))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3211 = v3210 * v3155; // %3211
        if ((!qcm_ps582_e_finite(v3211))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3212 = v3211 + v3126; // %3212
        if ((!qcm_ps582_e_finite(v3212))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3213 = v3204 * record.tint160.x; // %3213
        if ((!qcm_ps582_e_finite(v3213))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3214 = v3205 * record.tint160.y; // %3214
        if ((!qcm_ps582_e_finite(v3214))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3215 = v3206 * record.tint160.z; // %3215
        if ((!qcm_ps582_e_finite(v3215))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3236 = v3213; v3237 = v3214; v3238 = v3215; v3239 = v3212;
        v3240 = record.tint160.x; v3241 = record.tint160.y; v3242 = record.tint160.z;
    } else {
        precise float v3217 = record.colour224.x * record.colour224.x; // %3217
        if ((!qcm_ps582_e_finite(v3217))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3218 = record.colour224.y * record.colour224.y; // %3218
        if ((!qcm_ps582_e_finite(v3218))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3219 = record.colour224.z * record.colour224.z; // %3219
        if ((!qcm_ps582_e_finite(v3219))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3220 = v3217 + -1.0; // %3220
        if ((!qcm_ps582_e_finite(v3220))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3221 = v3218 + -1.0; // %3221
        if ((!qcm_ps582_e_finite(v3221))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3222 = v3219 + -1.0; // %3222
        if ((!qcm_ps582_e_finite(v3222))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3223 = v3155 * v3220; // %3223
        if ((!qcm_ps582_e_finite(v3223))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3224 = v3155 * v3221; // %3224
        if ((!qcm_ps582_e_finite(v3224))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3225 = v3155 * v3222; // %3225
        if ((!qcm_ps582_e_finite(v3225))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3226 = v3223 + 1.0; // %3226
        if ((!qcm_ps582_e_finite(v3226))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3227 = v3224 + 1.0; // %3227
        if ((!qcm_ps582_e_finite(v3227))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3228 = v3225 + 1.0; // %3228
        if ((!qcm_ps582_e_finite(v3228))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3229 = v3226 * record.tint160.x; // %3229
        if ((!qcm_ps582_e_finite(v3229))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3230 = v3227 * record.tint160.y; // %3230
        if ((!qcm_ps582_e_finite(v3230))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3231 = v3228 * record.tint160.z; // %3231
        if ((!qcm_ps582_e_finite(v3231))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3232 = v3229 * v3115; // %3232
        if ((!qcm_ps582_e_finite(v3232))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3233 = v3230 * v3116; // %3233
        if ((!qcm_ps582_e_finite(v3233))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3234 = v3231 * v3117; // %3234
        if ((!qcm_ps582_e_finite(v3234))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3236 = v3232; v3237 = v3233; v3238 = v3234; v3239 = v3126;
        v3240 = v3229; v3241 = v3230; v3242 = v3231;
    }
    precise float v3243 = v3150 * 2.0; // %3243
    if ((!qcm_ps582_e_finite(v3243))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3244 = v3243 + -1.0; // %3244
    if ((!qcm_ps582_e_finite(v3244))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3245 = v3151 * 2.0; // %3245
    if ((!qcm_ps582_e_finite(v3245))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3246 = v3245 + -1.0; // %3246
    if ((!qcm_ps582_e_finite(v3246))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3247 = v3244 + v3246; // %3247
    if ((!qcm_ps582_e_finite(v3247))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3248 = v3247 * 0.5; // %3248
    if ((!qcm_ps582_e_finite(v3248))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3249 = v3244 - v3246; // %3249
    if ((!qcm_ps582_e_finite(v3249))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3250 = v3249 * 0.5; // %3250
    if ((!qcm_ps582_e_finite(v3250))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3251 = abs(v3248); // %3251
    if ((!qcm_ps582_e_finite(v3251))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3252 = 1.0 - v3251; // %3252
    if ((!qcm_ps582_e_finite(v3252))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3253 = abs(v3250); // %3253
    if ((!qcm_ps582_e_finite(v3253))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3254 = v3252 - v3253; // %3254
    if ((!qcm_ps582_e_finite(v3254))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3255 = dot(float3(v3248, v3250, v3254), float3(v3248, v3250, v3254)); // %3255
    if ((!qcm_ps582_e_finite(v3255))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v3255 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v3256 = rsqrt(v3255); // %3256
    if ((!qcm_ps582_e_finite(v3256))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3257 = v3256 * v3248; // %3257
    if ((!qcm_ps582_e_finite(v3257))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3258 = v3256 * v3250; // %3258
    if ((!qcm_ps582_e_finite(v3258))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3259 = v3256 * v3254; // %3259
    if ((!qcm_ps582_e_finite(v3259))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3260 = v3257 * record.matrix112.x; // %3260
    if ((!qcm_ps582_e_finite(v3260))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3261 = mad(v3258, record.matrix112.z, v3260); // %3261
    if ((!qcm_ps582_e_finite(v3261))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3262 = v3257 * record.matrix112.y; // %3262
    if ((!qcm_ps582_e_finite(v3262))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3263 = mad(v3258, record.matrix112.w, v3262); // %3263
    if ((!qcm_ps582_e_finite(v3263))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3264 = v3259 * record.axis48.x; // %3264
    if ((!qcm_ps582_e_finite(v3264))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3265 = v3259 * record.axis48.y; // %3265
    if ((!qcm_ps582_e_finite(v3265))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3266 = v3261 * record.basis192.x; // %3266
    if ((!qcm_ps582_e_finite(v3266))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3267 = v3261 * record.basis192.y; // %3267
    if ((!qcm_ps582_e_finite(v3267))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3268 = v3264 + v3266; // %3268
    if ((!qcm_ps582_e_finite(v3268))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3269 = v3265 + v3267; // %3269
    if ((!qcm_ps582_e_finite(v3269))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3270 = v3263 * record.basis176.x; // %3270
    if ((!qcm_ps582_e_finite(v3270))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3271 = v3263 * record.basis176.y; // %3271
    if ((!qcm_ps582_e_finite(v3271))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3272 = v3268 + v3270; // %3272
    if ((!qcm_ps582_e_finite(v3272))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3273 = v3269 + v3271; // %3273
    if ((!qcm_ps582_e_finite(v3273))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool v3274 = (record.flags60 & 8u) != 0u; // %3274
    precise float v3275 = select(v3274, 1.0, 0.0); // %3275
    precise float v3276 = w.weight3103 * v3275; // %3276
    if ((!qcm_ps582_e_finite(v3276))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    float v3294 = (float)0; float v3295 = (float)0; float v3296 = (float)0;
    if (((record.flags60 & 1u) != 0u)) {
        precise float v3280 = v3272 + current.normal.x; // %3280
        if ((!qcm_ps582_e_finite(v3280))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3281 = v3273 + current.normal.y; // %3281
        if ((!qcm_ps582_e_finite(v3281))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3282 = dot(float3(v3280, v3281, current.normal.z), float3(v3280, v3281, current.normal.z)); // %3282
        if ((!qcm_ps582_e_finite(v3282))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        if ((v3282 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
        precise float v3283 = rsqrt(v3282); // %3283
        if ((!qcm_ps582_e_finite(v3283))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3284 = v3283 * v3280; // %3284
        if ((!qcm_ps582_e_finite(v3284))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3285 = v3283 * v3281; // %3285
        if ((!qcm_ps582_e_finite(v3285))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3286 = v3283 * current.normal.z; // %3286
        if ((!qcm_ps582_e_finite(v3286))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3294 = v3284; v3295 = v3285; v3296 = v3286;
    } else {
        if ((!qcm_ps582_e_finite(record.axis48.z) || !qcm_ps582_e_finite(record.basis192.z) || !qcm_ps582_e_finite(record.basis176.z))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3288 = v3259 * record.axis48.z; // %3288
        if ((!qcm_ps582_e_finite(v3288))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3289 = v3261 * record.basis192.z; // %3289
        if ((!qcm_ps582_e_finite(v3289))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3290 = v3288 + v3289; // %3290
        if ((!qcm_ps582_e_finite(v3290))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3291 = v3263 * record.basis176.z; // %3291
        if ((!qcm_ps582_e_finite(v3291))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3292 = v3290 + v3291; // %3292
        if ((!qcm_ps582_e_finite(v3292))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3294 = v3272; v3295 = v3273; v3296 = v3292;
    }
    precise float v3297 = v3294 - current.normal.x; // %3297
    if ((!qcm_ps582_e_finite(v3297))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3298 = v3295 - current.normal.y; // %3298
    if ((!qcm_ps582_e_finite(v3298))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3299 = v3296 - current.normal.z; // %3299
    if ((!qcm_ps582_e_finite(v3299))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3300 = v3297 * v3276; // %3300
    if ((!qcm_ps582_e_finite(v3300))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3301 = v3298 * v3276; // %3301
    if ((!qcm_ps582_e_finite(v3301))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3302 = v3299 * v3276; // %3302
    if ((!qcm_ps582_e_finite(v3302))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3303 = v3300 + current.normal.x; // %3303
    if ((!qcm_ps582_e_finite(v3303))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3304 = v3301 + current.normal.y; // %3304
    if ((!qcm_ps582_e_finite(v3304))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3305 = v3302 + current.normal.z; // %3305
    if ((!qcm_ps582_e_finite(v3305))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool v3306 = (record.flags60 & 4u) != 0u; // %3306
    precise float v3307 = select(v3306, 1.0, 0.0); // %3307
    precise float v3308 = w.weight3103 * v3307; // %3308
    if ((!qcm_ps582_e_finite(v3308))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3309 = v3236 - current.colour.x; // %3309
    if ((!qcm_ps582_e_finite(v3309))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3310 = v3237 - current.colour.y; // %3310
    if ((!qcm_ps582_e_finite(v3310))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3311 = v3238 - current.colour.z; // %3311
    if ((!qcm_ps582_e_finite(v3311))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3312 = v3309 * v3308; // %3312
    if ((!qcm_ps582_e_finite(v3312))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3313 = v3310 * v3308; // %3313
    if ((!qcm_ps582_e_finite(v3313))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3314 = v3311 * v3308; // %3314
    if ((!qcm_ps582_e_finite(v3314))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3315 = v3312 + current.colour.x; // %3315
    if ((!qcm_ps582_e_finite(v3315))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3316 = v3313 + current.colour.y; // %3316
    if ((!qcm_ps582_e_finite(v3316))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3317 = v3314 + current.colour.z; // %3317
    if ((!qcm_ps582_e_finite(v3317))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3318 = v3239 - carry.scalar2832; // %3318
    if ((!qcm_ps582_e_finite(v3318))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3319 = v3318 * v3308; // %3319
    if ((!qcm_ps582_e_finite(v3319))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3320 = v3319 + carry.scalar2832; // %3320
    if ((!qcm_ps582_e_finite(v3320))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3321 = v3308 * carry.values2836.x; // %3321
    if ((!qcm_ps582_e_finite(v3321))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3322 = carry.values2836.x - v3321; // %3322
    if ((!qcm_ps582_e_finite(v3322))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3323 = v3308 * carry.values2836.y; // %3323
    if ((!qcm_ps582_e_finite(v3323))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3324 = carry.values2836.y - v3323; // %3324
    if ((!qcm_ps582_e_finite(v3324))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3325 = v3308 * carry.values2836.z; // %3325
    if ((!qcm_ps582_e_finite(v3325))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3326 = carry.values2836.z - v3325; // %3326
    if ((!qcm_ps582_e_finite(v3326))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3327 = v3308 * carry.scalar2839; // %3327
    if ((!qcm_ps582_e_finite(v3327))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3328 = carry.scalar2839 - v3327; // %3328
    if ((!qcm_ps582_e_finite(v3328))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Original reload is located here. The pure API consumes its explicitly qualified value.
    float v3359 = (float)0; float v3360 = (float)0; float v3361 = (float)0;
    if (((prefix_reload.value & 131072u) == 0u)) {
        precise float v3334 = v3239 + asfloat(0xbdcccccdu); // %3334
        if ((!qcm_ps582_e_finite(v3334))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3335 = clamp(v3334, 0.0, 1.0); // %3335
        if ((!qcm_ps582_e_finite(v3335))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3336 = v3335 * asfloat(0x3f8e38e4u); // %3336
        if ((!qcm_ps582_e_finite(v3336))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3337 = 1.0 - v3336; // %3337
        if ((!qcm_ps582_e_finite(v3337))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3338 = clamp(v3337, 0.0, 1.0); // %3338
        if ((!qcm_ps582_e_finite(v3338))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3339 = v3338 * v3236; // %3339
        if ((!qcm_ps582_e_finite(v3339))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3340 = v3338 * v3237; // %3340
        if ((!qcm_ps582_e_finite(v3340))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3341 = v3338 * v3238; // %3341
        if ((!qcm_ps582_e_finite(v3341))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3342 = clamp(v3339, 0.0, 1.0); // %3342
        if ((!qcm_ps582_e_finite(v3342))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3343 = clamp(v3340, 0.0, 1.0); // %3343
        if ((!qcm_ps582_e_finite(v3343))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3344 = clamp(v3341, 0.0, 1.0); // %3344
        if ((!qcm_ps582_e_finite(v3344))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3345 = max(v3343, v3344); // %3345
        if ((!qcm_ps582_e_finite(v3345))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3346 = max(v3342, v3345); // %3346
        if ((!qcm_ps582_e_finite(v3346))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3353 = 0.0; // Original phi literal on maxCd<=0, not a readiness default.
        if ((v3346 > 0.0)) {
            // SAT guarantees finite maxCd in(0,1]; bitcast word in[1,0x3f800000].
            // Thus the original signed nsw subtraction stays representable.
            int v3349 = asint(v3346);
            int v3350 = 2129859010 - v3349;
            precise float v3351 = asfloat(v3350);
            if ((!qcm_ps582_e_finite(v3351))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
            v3353 = v3351;
        }
        precise float v3354 = v3353 * record.mfp252; // %3354
        if ((!qcm_ps582_e_finite(v3354))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3355 = v3354 * v3342; // %3355
        if ((!qcm_ps582_e_finite(v3355))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3356 = v3354 * v3343; // %3356
        if ((!qcm_ps582_e_finite(v3356))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3357 = v3354 * v3344; // %3357
        if ((!qcm_ps582_e_finite(v3357))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3359 = v3355; v3360 = v3356; v3361 = v3357;
    } else {
        v3359 = record.mfp252; v3360 = record.mfp252; v3361 = record.mfp252;
    }
    precise float v3362 = v3359 - carry.mfp2829.x; // %3362
    if ((!qcm_ps582_e_finite(v3362))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3363 = v3360 - carry.mfp2829.y; // %3363
    if ((!qcm_ps582_e_finite(v3363))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3364 = v3361 - carry.mfp2829.z; // %3364
    if ((!qcm_ps582_e_finite(v3364))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3365 = v3362 * v3308; // %3365
    if ((!qcm_ps582_e_finite(v3365))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3366 = v3363 * v3308; // %3366
    if ((!qcm_ps582_e_finite(v3366))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3367 = v3364 * v3308; // %3367
    if ((!qcm_ps582_e_finite(v3367))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3368 = v3365 + carry.mfp2829.x; // %3368
    if ((!qcm_ps582_e_finite(v3368))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3369 = v3366 + carry.mfp2829.y; // %3369
    if ((!qcm_ps582_e_finite(v3369))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3370 = v3367 + carry.mfp2829.z; // %3370
    if ((!qcm_ps582_e_finite(v3370))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3371 = w.weight3103 + current.coverage_add; // %3371
    if ((!qcm_ps582_e_finite(v3371))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3372 = clamp(v3371, 0.0, 1.0); // %3372
    if ((!qcm_ps582_e_finite(v3372))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3373 = normal.scalar3145 - carry.scalar2834; // %3373
    if ((!qcm_ps582_e_finite(v3373))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3374 = v3373 * v3276; // %3374
    if ((!qcm_ps582_e_finite(v3374))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3375 = v3374 + carry.scalar2834; // %3375
    if ((!qcm_ps582_e_finite(v3375))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3376 = normal.sample3130.z - carry.scalar2835; // %3376
    if ((!qcm_ps582_e_finite(v3376))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3377 = v3376 * v3276; // %3377
    if ((!qcm_ps582_e_finite(v3377))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3378 = v3377 + carry.scalar2835; // %3378
    if ((!qcm_ps582_e_finite(v3378))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3379 = dot(float3(v3236, v3237, v3238), asfloat(uint3(0x3e59b3d0u, 0x3f371759u, 0x3d93dd98u))); // %3379
    if ((!qcm_ps582_e_finite(v3379))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3383 = scene27.value.y * v3379; // %3383
    if ((!qcm_ps582_e_finite(v3383))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3384 = v3383 + scene27.value.x; // %3384
    if ((!qcm_ps582_e_finite(v3384))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3385 = clamp(v3384, 0.0, 1.0); // %3385
    if ((!qcm_ps582_e_finite(v3385))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3391 = record.scalar240.x;
    if ((record.scalar240.x < 0.0)) {
        uint scene_issues = qcm_ps582_e_gate(scene23.gate);
        if ((scene_issues != 0u)) { r.issues = scene_issues; return r; }
        if ((!qcm_ps582_e_finite(scene23.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3391 = scene23.value;
    }
    precise float v3392 = v3391 + record.scalar240.y; // %3392
    if ((!qcm_ps582_e_finite(v3392))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3393 = v3385 - carry.scalar2840; // %3393
    if ((!qcm_ps582_e_finite(v3393))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3394 = v3393 * w.weight3103; // %3394
    if ((!qcm_ps582_e_finite(v3394))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3395 = v3394 + carry.scalar2840; // %3395
    if ((!qcm_ps582_e_finite(v3395))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3396 = v3392 * w.weight3103; // %3396
    if ((!qcm_ps582_e_finite(v3396))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3397 = max(carry.scalar2841, v3396); // %3397
    if ((!qcm_ps582_e_finite(v3397))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3398 = max(carry.scalar2842, w.weight3103); // %3398
    if ((!qcm_ps582_e_finite(v3398))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.colour3236 = float3(v3236, v3237, v3238); r.scalar3239 = v3239;
    r.tint3240 = float3(v3240, v3241, v3242); r.normal3294 = float3(v3294, v3295, v3296);
    r.normal3303 = float3(v3303, v3304, v3305); r.colour3315 = float3(v3315, v3316, v3317);
    r.scalar3320 = v3320; r.values3322 = float3(v3322, v3324, v3326); r.scalar3328 = v3328;
    r.mfp3368 = float3(v3368, v3369, v3370); r.coverage3372 = v3372;
    r.scalar3375 = v3375; r.scalar3378 = v3378; r.scalar3395 = v3395; r.scalar3397 = v3397; r.scalar3398 = v3398;
    r.computed = 1u; return r;
}

// A real successful computed prefix may feed unchanged own186 record_apply directly.
// Do not call own186 surface_phi on these already-blended values a second time.
qcm_ps582_w_ProcessedPrefix qcm_ps582_ws_processed_prefix(qcm_ps582_ws_Result x) {
    qcm_ps582_w_ProcessedPrefix r = (qcm_ps582_w_ProcessedPrefix)0;
    r.issues = x.issues;
    if ((x.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.tint3240 = x.tint3240; r.colour3315 = x.colour3315;
    r.normal3303 = x.normal3303; r.coverage_add3372 = x.coverage3372;
    // Internal source producer, not caller-supplied readiness or OriginalGPU.
    r.gate = qcm_ps582_e_Gate_make(1u, 1u, 2u); r.computed = 1u; return r;
}

