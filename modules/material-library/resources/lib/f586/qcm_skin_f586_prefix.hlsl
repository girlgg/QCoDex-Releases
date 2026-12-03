// Complete value records and forward-used function declarations.
struct qcm_F586PGate { uint provided; uint qualified; uint origin; };
struct qcm_F586PWord { qcm_F586PGate gate; uint value; };
struct qcm_F586PWord4 { qcm_F586PGate gate; uint4 value; };
struct qcm_F586PScalar { qcm_F586PGate gate; float value; };
struct qcm_F586PVec2 { qcm_F586PGate gate; float2 value; };
struct qcm_F586PVec3 { qcm_F586PGate gate; float3 value; };
struct qcm_F586PScopeInputs {
    qcm_F586PWord4 pipeline; // original GPU_PIPELINE_ID106..109, exact U32
    qcm_F586PWord4 t24_786448; // 64*pipeline.w + base, branch-only
    qcm_F586PWord4 t24_786464;
    qcm_F586PWord4 t24_786480;
    qcm_F586PWord4 t0_instance_bits; // exact bit patterns of 84*pipeline.z+68/+76
    qcm_F586PWord4 t24_entity_4194304; // 40*selected entity168 + base
    qcm_F586PWord4 t24_entity_4194320;
    qcm_F586PWord4 t24_entity_4194336;
};
struct qcm_F586PScope {
    uint issues; uint computed;
    uint grid171; uint material_list172; uint instance167; uint entity168;
    uint4 selected_bits197_200;
    float2 entity184_185; bool tint204; uint class207;
};
struct qcm_F586PNoisePlan { uint issues; uint computed; int3 coords[4]; };
struct qcm_F586PAffine { uint issues; uint computed; float sample2724; float scalar2725; float weight2726; };
struct qcm_F586POverride { uint issues; uint computed; float3 color2772; float3 emission2775; };
struct qcm_F586PInstance { uint issues; uint computed; float3 color2799; float3 emission2816; };
struct qcm_F586POverlayPlan { uint issues; uint computed; uint permission2905; bool needs_grid; };
struct qcm_F586PVec4 { qcm_F586PGate gate; float4 value; };
struct qcm_F586PFrameOverride { uint issues;uint computed;float3 rgb579;float weight582; };
struct qcm_F586PFrame {
    uint issues;uint computed;float2 scaled_pixel123_124;float2 classification_uv251_253;
    float3 selfvis245;float3 position281_283_285;float3 position282_284_285;
};
struct qcm_F586PClassPlan { uint issues;uint computed;uint flags588;uint scene24_low2;
    uint scene24_mid2;bool needs_t81;float2 uv251_253; };
struct qcm_F586PClass { uint issues;uint computed;uint flags634;bool classified607; };
qcm_F586PGate qcm_F586PGate_make(uint provided, uint qualified, uint origin);
qcm_F586PWord qcm_F586PWord_make(qcm_F586PGate gate, uint value);
qcm_F586PWord4 qcm_F586PWord4_make(qcm_F586PGate gate, uint4 value);
qcm_F586PScalar qcm_F586PScalar_make(qcm_F586PGate gate, float value);
qcm_F586PVec2 qcm_F586PVec2_make(qcm_F586PGate gate, float2 value);
qcm_F586PVec3 qcm_F586PVec3_make(qcm_F586PGate gate, float3 value);
uint qcm_f586p_gate(qcm_F586PGate g);
bool qcm_f586p_finite(float x);
bool qcm_f586p_finite2(float2 x);
bool qcm_f586p_finite3(float3 x);
qcm_F586PScopeInputs qcm_F586PScopeInputs_make(qcm_F586PWord4 pipeline, qcm_F586PWord4 t24_786448, qcm_F586PWord4 t24_786464, qcm_F586PWord4 t24_786480, qcm_F586PWord4 t0_instance_bits, qcm_F586PWord4 t24_entity_4194304, qcm_F586PWord4 t24_entity_4194320, qcm_F586PWord4 t24_entity_4194336);
qcm_F586PScope qcm_f586p_scope(qcm_F586PScopeInputs i);
qcm_F586PNoisePlan qcm_f586p_noise_plan(qcm_F586PVec2 pixel, qcm_F586PScalar camera9x, qcm_F586PScalar scene39z);
qcm_F586PAffine qcm_f586p_affine(qcm_F586PWord4 raw8, qcm_F586PWord4 raw36xy, qcm_F586PScalar scene23x, qcm_F586PVec2 entity184_185, qcm_F586PScalar resource5R);
qcm_F586POverride qcm_f586p_override(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PVec3 color, qcm_F586PVec3 emission, qcm_F586PWord scene20x, qcm_F586PVec3 frame_rgb579, qcm_F586PScalar frame_weight582);
uint qcm_f586p_half_issues(uint h);
qcm_F586PInstance qcm_f586p_instance(qcm_F586PScope scope, qcm_F586POverride overridden, qcm_F586PWord raw77w);
qcm_F586POverlayPlan qcm_f586p_overlay_plan(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PScalar camera5x, qcm_F586PWord scene248z);
qcm_F586PVec4 qcm_F586PVec4_make(qcm_F586PGate gate, float4 value);
bool qcm_f586p_finite4(float4 x);
qcm_F586PFrameOverride qcm_f586p_frame_override(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PVec2 scaled_pixel123_124, qcm_F586PVec2 camera8zw, qcm_F586PWord t8_flags316, qcm_F586PWord t8_word318, qcm_F586PVec4 scene22, qcm_F586PScalar scene504z, qcm_F586PVec4 scene21);
qcm_F586PFrame qcm_f586p_frame(qcm_F586PVec2 pixel110_111, qcm_F586PScalar camera9x, qcm_F586PVec3 selfvis78, qcm_F586PWord front, qcm_F586PVec2 camera8zw, qcm_F586PVec3 scene134, qcm_F586PVec3 scene135, qcm_F586PVec3 scene136, qcm_F586PScalar builtin_w112);
qcm_F586PClassPlan qcm_f586p_class_plan(qcm_F586PScalar sh_red_x89, qcm_F586PScalar camera5x, qcm_F586PWord scene24x, qcm_F586PFrame frame);
qcm_F586PClass qcm_f586p_class_finish(qcm_F586PClassPlan plan, qcm_F586PScalar t81_r598, qcm_F586PScalar scene348x);
// Registered bounded own f586 prefix/instance producers when this candidate is applied.
// Original full PS f586a610...70cc, original-f586.txt line space F.
// These functions do not supply original buffers, resources or native varyings.
static const uint qcm_f586p_missing = 1u;
static const uint qcm_f586p_qualification = 2u;
static const uint qcm_f586p_nonfinite = 4u;
static const uint qcm_f586p_domain = 8u;
static const uint qcm_f586p_unsupported = 16u;

qcm_F586PGate qcm_F586PGate_make(uint provided, uint qualified, uint origin) { qcm_F586PGate result_struct = {provided, qualified, origin}; return result_struct; }
qcm_F586PWord qcm_F586PWord_make(qcm_F586PGate gate, uint value) { qcm_F586PWord result_struct = {gate, value}; return result_struct; }
qcm_F586PWord4 qcm_F586PWord4_make(qcm_F586PGate gate, uint4 value) { qcm_F586PWord4 result_struct = {gate, value}; return result_struct; }
qcm_F586PScalar qcm_F586PScalar_make(qcm_F586PGate gate, float value) { qcm_F586PScalar result_struct = {gate, value}; return result_struct; }
qcm_F586PVec2 qcm_F586PVec2_make(qcm_F586PGate gate, float2 value) { qcm_F586PVec2 result_struct = {gate, value}; return result_struct; }
qcm_F586PVec3 qcm_F586PVec3_make(qcm_F586PGate gate, float3 value) { qcm_F586PVec3 result_struct = {gate, value}; return result_struct; }uint qcm_f586p_gate(qcm_F586PGate g) {
    if (g.provided == 0u) { return qcm_f586p_missing; }
    if (g.provided != 1u || g.qualified != 1u || (g.origin != 1u && g.origin != 2u)) {
        return qcm_f586p_qualification;
    }
    return 0u;
}
bool qcm_f586p_finite(float x) { return abs(x) <= asfloat(0x7f7fffffu); }
bool qcm_f586p_finite2(float2 x) { return all(abs(x) <= ((float2)(asfloat(0x7f7fffffu)))); }
bool qcm_f586p_finite3(float3 x) { return all(abs(x) <= ((float3)(asfloat(0x7f7fffffu)))); }


qcm_F586PScopeInputs qcm_F586PScopeInputs_make(qcm_F586PWord4 pipeline, qcm_F586PWord4 t24_786448, qcm_F586PWord4 t24_786464, qcm_F586PWord4 t24_786480, qcm_F586PWord4 t0_instance_bits, qcm_F586PWord4 t24_entity_4194304, qcm_F586PWord4 t24_entity_4194320, qcm_F586PWord4 t24_entity_4194336) { qcm_F586PScopeInputs result_struct = {pipeline, t24_786448, t24_786464, t24_786480, t0_instance_bits, t24_entity_4194304, t24_entity_4194320, t24_entity_4194336}; return result_struct; }// F423..517. Resource addresses are semantic caller obligations, never CPU image ordinals.
qcm_F586PScope qcm_f586p_scope(qcm_F586PScopeInputs i) {
    qcm_F586PScope r = (qcm_F586PScope)0;
    r.issues = qcm_f586p_gate(i.pipeline.gate) | qcm_f586p_gate(i.t24_786464.gate) |
        qcm_f586p_gate(i.t24_786480.gate) | qcm_f586p_gate(i.t24_entity_4194304.gate) |
        qcm_f586p_gate(i.t24_entity_4194320.gate) | qcm_f586p_gate(i.t24_entity_4194336.gate);
    if (r.issues != 0u) { return r; }
    uint selected161 = i.t24_786464.value.x;
    uint selected162 = i.t24_786464.value.y;
    uint selected169 = i.t24_786480.value.y;
    bool selected170 = false;
    r.instance167 = i.t24_786480.value.x;
    r.entity168 = i.t24_786464.value.w;
    if ((i.pipeline.value.y & 1u) != 0u) {
        r.issues = qcm_f586p_gate(i.t24_786448.gate);
        if (r.issues != 0u) { return r; }
        selected161 = i.t24_786448.value.w;
        selected162 = i.t24_786464.value.x;
        selected169 = 0u;
    } else if (i.pipeline.value.z != 1048575u) {
        r.issues = qcm_f586p_gate(i.t0_instance_bits.gate);
        if (r.issues != 0u) { return r; }
        selected161 = selected161 & 65535u;
        selected170 = true;
    }
    r.grid171 = selected161 & 65535u;
    r.material_list172 = selected162 & 65535u;
    r.selected_bits197_200 = i.t24_entity_4194304.value;
    if (selected170) { r.selected_bits197_200 = i.t0_instance_bits.value; }
    r.entity184_185 = asfloat(i.t24_entity_4194320.value.xy);
    r.tint204 = (i.t24_entity_4194320.value.w & (1u << (selected169 & 31u))) != 0u;
    uint low205 = i.t24_entity_4194336.value.x & 255u;
    precise float v206 = float(low205);
    r.class207 = uint(v206);
    r.computed = 1u;
    return r;
}

// F419..422 and F954..978: four actual t35 space2 mip0 Loads, not four free Random629 values.
// Caller binds the same own argument code35 image and checks actual 128x128x64 view metadata.
qcm_F586PNoisePlan qcm_f586p_noise_plan(qcm_F586PVec2 pixel, qcm_F586PScalar camera9x, qcm_F586PScalar scene39z) {
    qcm_F586PNoisePlan r = (qcm_F586PNoisePlan)0;
    r.issues = qcm_f586p_gate(pixel.gate) | qcm_f586p_gate(camera9x.gate) | qcm_f586p_gate(scene39z.gate);
    if (r.issues != 0u) { return r; }
    if (!qcm_f586p_finite2(pixel.value) || !qcm_f586p_finite(camera9x.value) || !qcm_f586p_finite(scene39z.value)) {
        r.issues = qcm_f586p_nonfinite; return r;
    }
    precise float v123 = camera9x.value * pixel.value.x;
    precise float v124 = camera9x.value * pixel.value.y;
    if (!qcm_f586p_finite(v123) || !qcm_f586p_finite(v124)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (v123 < -2147483648.0 || v123 >= 2147483648.0 || v124 < -2147483648.0 || v124 >= 2147483648.0) {
        r.issues=qcm_f586p_domain; return r;
    }
    precise float v613 = float(int(v123)); precise float v614 = float(int(v124));
    {
        uint k = 0u;
        precise float v615 = float(k);
        precise float v616 = v615 * asfloat(0x42c13faau);
        precise float v617 = v615 * asfloat(0x4291e10eu);
        precise float v618 = v616 + v613; precise float v619 = v617 + v614;
        if (!qcm_f586p_finite(v618) || !qcm_f586p_finite(v619)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v620 = v618 % 128.0; precise float v621 = v619 % 128.0;
        precise float v626 = scene39z.value % 64.0;
        if (!qcm_f586p_finite(v620) || !qcm_f586p_finite(v621) || !qcm_f586p_finite(v626)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        // This preview domain requires in-range real loads; original OOB/native return is unaccepted.
        if (v620 < 0.0 || v621 < 0.0 || v626 < 0.0 || v626 >= 64.0) { r.issues=qcm_f586p_domain; return r; }
        r.coords[k] = int3(int(v620), int(v621), int(uint(v626)));
    }
    {
        uint k = 1u;
        precise float v615 = float(k);
        precise float v616 = v615 * asfloat(0x42c13faau);
        precise float v617 = v615 * asfloat(0x4291e10eu);
        precise float v618 = v616 + v613; precise float v619 = v617 + v614;
        if (!qcm_f586p_finite(v618) || !qcm_f586p_finite(v619)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v620 = v618 % 128.0; precise float v621 = v619 % 128.0;
        precise float v626 = scene39z.value % 64.0;
        if (!qcm_f586p_finite(v620) || !qcm_f586p_finite(v621) || !qcm_f586p_finite(v626)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        // This preview domain requires in-range real loads; original OOB/native return is unaccepted.
        if (v620 < 0.0 || v621 < 0.0 || v626 < 0.0 || v626 >= 64.0) { r.issues=qcm_f586p_domain; return r; }
        r.coords[k] = int3(int(v620), int(v621), int(uint(v626)));
    }
    {
        uint k = 2u;
        precise float v615 = float(k);
        precise float v616 = v615 * asfloat(0x42c13faau);
        precise float v617 = v615 * asfloat(0x4291e10eu);
        precise float v618 = v616 + v613; precise float v619 = v617 + v614;
        if (!qcm_f586p_finite(v618) || !qcm_f586p_finite(v619)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v620 = v618 % 128.0; precise float v621 = v619 % 128.0;
        precise float v626 = scene39z.value % 64.0;
        if (!qcm_f586p_finite(v620) || !qcm_f586p_finite(v621) || !qcm_f586p_finite(v626)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        // This preview domain requires in-range real loads; original OOB/native return is unaccepted.
        if (v620 < 0.0 || v621 < 0.0 || v626 < 0.0 || v626 >= 64.0) { r.issues=qcm_f586p_domain; return r; }
        r.coords[k] = int3(int(v620), int(v621), int(uint(v626)));
    }
    {
        uint k = 3u;
        precise float v615 = float(k);
        precise float v616 = v615 * asfloat(0x42c13faau);
        precise float v617 = v615 * asfloat(0x4291e10eu);
        precise float v618 = v616 + v613; precise float v619 = v617 + v614;
        if (!qcm_f586p_finite(v618) || !qcm_f586p_finite(v619)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v620 = v618 % 128.0; precise float v621 = v619 % 128.0;
        precise float v626 = scene39z.value % 64.0;
        if (!qcm_f586p_finite(v620) || !qcm_f586p_finite(v621) || !qcm_f586p_finite(v626)) {
            r.issues=qcm_f586p_nonfinite; return r;
        }
        // This preview domain requires in-range real loads; original OOB/native return is unaccepted.
        if (v620 < 0.0 || v621 < 0.0 || v626 < 0.0 || v626 >= 64.0) { r.issues=qcm_f586p_domain; return r; }
        r.coords[k] = int3(int(v620), int(v621), int(uint(v626)));
    }
    r.computed=1u; return r;
}

// F3368..3461. raw36xy are original +56 bit patterns, resource5R is actual own +112 sampled R.
qcm_F586PAffine qcm_f586p_affine(qcm_F586PWord4 raw8, qcm_F586PWord4 raw36xy, qcm_F586PScalar scene23x, qcm_F586PVec2 entity184_185, qcm_F586PScalar resource5R) {
    qcm_F586PAffine r = (qcm_F586PAffine)0;
    r.issues=qcm_f586p_gate(raw8.gate)|qcm_f586p_gate(scene23x.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(scene23x.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.scalar2725=scene23x.value; r.weight2726=1.0;
    if ((raw8.value.y & 4u)==0u) { r.computed=1u; return r; }
    r.issues=qcm_f586p_gate(raw36xy.gate);
    if (r.issues!=0u) { return r; }
    precise float sample2694 = 0.0;
    if ((raw8.value.y & 2u)!=0u) {
        r.issues=qcm_f586p_gate(resource5R.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite(resource5R.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        sample2694=resource5R.value;
    }
    precise float v2701 = asfloat(raw36xy.value.x); precise float v2702 = asfloat(raw36xy.value.y);
    if (!qcm_f586p_finite(v2701) || !qcm_f586p_finite(v2702)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v2704 = select(v2701>=0.0, v2701, scene23x.value);
    precise float v2716 = v2704; precise float v2717 = v2702; precise float v2718 = 1.0;
    if ((raw8.value.z & 0x10000000u)!=0u) {
        r.issues=qcm_f586p_gate(entity184_185.gate);
        if (r.issues!=0u) { return r; }
        if (!qcm_f586p_finite2(entity184_185.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        precise float v2710 = entity184_185.value.x-scene23x.value;
        precise float v2711 = v2710+v2704; precise float v2712 = v2711*entity184_185.value.y;
        precise float v2713 = v2712+scene23x.value; precise float v2714 = v2702*entity184_185.value.y;
        if (!qcm_f586p_finite(v2710)||!qcm_f586p_finite(v2711)||!qcm_f586p_finite(v2712)||
            !qcm_f586p_finite(v2713)||!qcm_f586p_finite(v2714)) { r.issues=qcm_f586p_nonfinite; return r; }
        v2716=v2713; v2717=v2714; v2718=entity184_185.value.y;
    }
    precise float v2719 = 1.0-v2718;
    if (!qcm_f586p_finite(v2719)) { r.issues=qcm_f586p_nonfinite; return r; }
    precise float v2720 = clamp(v2719,0.0,1.0);
    precise float v2721 = v2717*sample2694; precise float v2722 = v2721+v2716;
    if (!qcm_f586p_finite(v2721)||!qcm_f586p_finite(v2722)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.sample2724=sample2694; r.scalar2725=v2722; r.weight2726=v2720; r.computed=1u; return r;
}

// F3483..3534: colour mask16 and emission mask32 are independent original branches.
qcm_F586POverride qcm_f586p_override(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PVec3 color, qcm_F586PVec3 emission, qcm_F586PWord scene20x, qcm_F586PVec3 frame_rgb579, qcm_F586PScalar frame_weight582) {
    qcm_F586POverride r = (qcm_F586POverride)0;
    r.issues=qcm_f586p_gate(raw8.gate)|qcm_f586p_gate(color.gate)|qcm_f586p_gate(emission.gate)|scope.issues;
    if (scope.computed!=1u && r.issues==0u) { r.issues=qcm_f586p_qualification; }
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite3(color.value)||!qcm_f586p_finite3(emission.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    r.color2772=color.value; r.emission2775=emission.value;
    if ((scope.class207 & 6u)==6u && (raw8.value.y & 32u)!=0u) {
        r.issues=qcm_f586p_gate(scene20x.gate); if (r.issues!=0u) { return r; }
        if ((scene20x.value & 48u)!=0u) {
            r.issues=qcm_f586p_gate(frame_rgb579.gate)|qcm_f586p_gate(frame_weight582.gate);
            if (r.issues!=0u) { return r; }
            if (!qcm_f586p_finite3(frame_rgb579.value)||!qcm_f586p_finite(frame_weight582.value)) { r.issues=qcm_f586p_nonfinite; return r; }
        }
        if ((scene20x.value & 16u)!=0u) {
            precise float3 difference = frame_rgb579.value-color.value;
            precise float3 product = difference*frame_weight582.value; precise float3 sum = product+color.value;
            if (!qcm_f586p_finite3(difference)||!qcm_f586p_finite3(product)||!qcm_f586p_finite3(sum)) { r.issues=qcm_f586p_nonfinite; return r; }
            r.color2772=sum;
        }
        if ((scene20x.value & 32u)!=0u) {
            precise float3 difference = frame_rgb579.value-emission.value;
            precise float3 product = difference*frame_weight582.value; precise float3 sum = product+emission.value;
            if (!qcm_f586p_finite3(difference)||!qcm_f586p_finite3(product)||!qcm_f586p_finite3(sum)) { r.issues=qcm_f586p_nonfinite; return r; }
            r.emission2775=sum;
        }
    }
    r.computed=1u; return r;
}
uint qcm_f586p_half_issues(uint h) {
    uint exponent = h & 0x7c00u; uint mantissa = h & 0x03ffu;
    if (exponent==0x7c00u) { return qcm_f586p_nonfinite; }
    if (exponent==0u && mantissa!=0u) { return qcm_f586p_unsupported; }
    return 0u;
}
// F3535..3581. Every original half decode executes even when the E multiplier branch is skipped.
// Normal/zero finite half domain only; unknown original legacy-subnormal semantics are unsupported.
qcm_F586PInstance qcm_f586p_instance(qcm_F586PScope scope, qcm_F586POverride overridden, qcm_F586PWord raw77w) {
    qcm_F586PInstance r = (qcm_F586PInstance)0;
    r.issues=scope.issues|overridden.issues;
    if ((scope.computed!=1u || overridden.computed!=1u) && r.issues==0u) { r.issues=qcm_f586p_qualification; }
    if (r.issues!=0u) { return r; }
    uint4 w = scope.selected_bits197_200;
    uint h2780 = w.x & 65535u; uint h2782 = w.x>>16u; uint h2784 = w.y & 65535u;
    uint h2788 = (w.z<<4u)&32752u; uint h2791 = (w.z>>7u)&32752u;
    uint h2794 = (w.z>>22u)<<5u; uint h2797 = w.w & 65535u;
    r.issues=qcm_f586p_half_issues(h2780)|qcm_f586p_half_issues(h2782)|qcm_f586p_half_issues(h2784)|
        qcm_f586p_half_issues(h2788)|qcm_f586p_half_issues(h2791)|qcm_f586p_half_issues(h2794)|qcm_f586p_half_issues(h2797);
    if (r.issues!=0u) { return r; }
    precise float v2781 = float2(f16tof32((h2780) & 65535u), f16tof32((h2780) >> 16u)).x; precise float v2783 = float2(f16tof32((h2782) & 65535u), f16tof32((h2782) >> 16u)).x;
    precise float v2785 = float2(f16tof32((h2784) & 65535u), f16tof32((h2784) >> 16u)).x; precise float v2789 = float2(f16tof32((h2788) & 65535u), f16tof32((h2788) >> 16u)).x;
    precise float v2792 = float2(f16tof32((h2791) & 65535u), f16tof32((h2791) >> 16u)).x; precise float v2795 = float2(f16tof32((h2794) & 65535u), f16tof32((h2794) >> 16u)).x;
    precise float v2798 = float2(f16tof32((h2797) & 65535u), f16tof32((h2797) >> 16u)).x;
    precise float v2799 = v2781*overridden.color2772.x;
    precise float v2800 = v2783*overridden.color2772.y; precise float v2801 = v2785*overridden.color2772.z;
    r.color2799=float3(v2799, v2800, v2801); r.emission2816=overridden.emission2775;
    if (!qcm_f586p_finite3(r.color2799)) { r.issues=qcm_f586p_nonfinite; return r; }
    if (scope.tint204) {
        r.issues=qcm_f586p_gate(raw77w.gate); if (r.issues!=0u) { return r; }
        precise float v2806 = asfloat(raw77w.value);
        if (!qcm_f586p_finite(v2806)) { r.issues=qcm_f586p_nonfinite; return r; }
        if (v2806==0.0) {
            precise float v2809 = v2789*overridden.emission2775.x; precise float v2810 = v2809*v2798;
            precise float v2811 = v2792*overridden.emission2775.y; precise float v2812 = v2811*v2798;
            precise float v2813 = v2795*overridden.emission2775.z; precise float v2814 = v2813*v2798;
            if (!qcm_f586p_finite(v2809)||!qcm_f586p_finite(v2811)||!qcm_f586p_finite(v2813)||
                !qcm_f586p_finite(v2810)||!qcm_f586p_finite(v2812)||!qcm_f586p_finite(v2814)) { r.issues=qcm_f586p_nonfinite; return r; }
            r.emission2816=float3(v2810, v2812, v2814);
        }
    }
    r.computed=1u; return r;
}

// F3621..3690. Sentinel65535 is original skip; head0 is not a substitute for this source decision.
qcm_F586POverlayPlan qcm_f586p_overlay_plan(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PScalar camera5x, qcm_F586PWord scene248z) {
    qcm_F586POverlayPlan r = (qcm_F586POverlayPlan)0;
    r.issues=qcm_f586p_gate(raw8.gate)|scope.issues;
    if (scope.computed!=1u && r.issues==0u) { r.issues=qcm_f586p_qualification; }
    if (r.issues!=0u) { return r; }
    if ((raw8.value.x & 0x20000000u)!=0u) { r.computed=1u; return r; }
    r.issues=qcm_f586p_gate(camera5x.gate)|qcm_f586p_gate(scene248z.gate);
    if (r.issues!=0u) { return r; }
    if (!qcm_f586p_finite(camera5x.value)) { r.issues=qcm_f586p_nonfinite; return r; }
    bool v2867 = camera5x.value!=0.0 && scene248z.value!=0u;
    bool v2868 = scope.grid171!=65535u;
    if ((raw8.value.x & 0x40000000u)!=0u) { r.issues=qcm_f586p_unsupported; return r; }
    bool v2900 = true;
    r.permission2905=select(v2900, 1u, 0u);
    r.needs_grid=v2868 && (v2867 || v2900);
    r.computed=1u; return r;
}


qcm_F586PVec4 qcm_F586PVec4_make(qcm_F586PGate gate, float4 value) { qcm_F586PVec4 result_struct = {gate, value}; return result_struct; }bool qcm_f586p_finite4(float4 x) { return all(abs(x)<=((float4)(asfloat(0x7f7fffffu)))); }
// F615..918: complete original procedural producer, including both actual source branches.
// t8 words belong to selected scope.instance167 at original byte260/268; no native value is inferred.
qcm_F586PFrameOverride qcm_f586p_frame_override(qcm_F586PWord4 raw8, qcm_F586PScope scope, qcm_F586PVec2 scaled_pixel123_124, qcm_F586PVec2 camera8zw, qcm_F586PWord t8_flags316, qcm_F586PWord t8_word318, qcm_F586PVec4 scene22, qcm_F586PScalar scene504z, qcm_F586PVec4 scene21) {
    qcm_F586PFrameOverride r = (qcm_F586PFrameOverride)0;
    r.issues=qcm_f586p_gate(raw8.gate)|scope.issues;
    if (scope.computed!=1u && r.issues==0u) {r.issues=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    r.rgb579=((float3)(1.0));r.weight582=0.0;
    if ((scope.class207&6u)!=6u || (raw8.value.y&32u)==0u) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(scaled_pixel123_124.gate);
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite2(scaled_pixel123_124.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (any(scaled_pixel123_124.value<((float2)(0.0))) ||
        any(scaled_pixel123_124.value>=((float2)(4294967296.0)))) {r.issues=qcm_f586p_domain;return r;}
    uint v310 = uint(scaled_pixel123_124.value.x);uint v311 = uint(scaled_pixel123_124.value.y);
    uint v312 = scope.instance167+1u;
    uint v337 = 0u;bool v338 = true;precise float v339 = 0.0;
    if (v312>1u) {
        r.issues=qcm_f586p_gate(t8_flags316.gate)|qcm_f586p_gate(t8_word318.gate);
        if (r.issues!=0u) {return r;}
        uint v319 = t8_word318.value&255u;precise float v320 = float(v319);
        precise float v321 = v320*asfloat(0x3b808081u);
        if (!qcm_f586p_finite(v321)) {r.issues=qcm_f586p_nonfinite;return r;}
        v339=v321;
        if ((scope.class207&2u)!=0u) {
            uint v324 = scope.selected_bits197_200.y>>16u;
            r.issues=qcm_f586p_half_issues(v324);if (r.issues!=0u) {return r;}
            precise float v325 = float2(f16tof32((v324) & 65535u), f16tof32((v324) >> 16u)).x;
            precise float v326 = 1.0-v321;precise float v327 = v325*v326;precise float v328 = 1.0-v327;
            if (!qcm_f586p_finite(v326)||!qcm_f586p_finite(v327)||!qcm_f586p_finite(v328)) {
                r.issues=qcm_f586p_nonfinite;return r;}
            v339=v328;
        }
        if ((t8_flags316.value&131072u)!=0u) {v337=(t8_flags316.value>>20u)&1u;v338=false;}
    }
    if (v338 || v339==0.0) {r.computed=1u;return r;}
    r.issues=qcm_f586p_gate(camera8zw.gate)|qcm_f586p_gate(scene22.gate)|qcm_f586p_gate(scene504z.gate);
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite2(camera8zw.value)||!qcm_f586p_finite4(scene22.value)||!qcm_f586p_finite(scene504z.value)) {
        r.issues=qcm_f586p_nonfinite;return r;}
    if (scene22.value.x==0.0) {r.issues=qcm_f586p_domain;return r;}
    precise float v345 = select((v337!=0u), 1.0-v339, v339); // F673
    if (!qcm_f586p_finite(v345)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v348 = float(v311); // F676
    if (!qcm_f586p_finite(v348)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v349 = camera8zw.value.y*v348; // F677
    if (!qcm_f586p_finite(v349)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v350 = scene22.value.x*2.0; // F678
    if (!qcm_f586p_finite(v350)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v351 = v349-v345; // F679
    if (!qcm_f586p_finite(v351)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v352 = v351+scene22.value.x; // F680
    if (!qcm_f586p_finite(v352)) { r.issues=qcm_f586p_nonfinite;return r; }
    if (v350==0.0) { r.issues=qcm_f586p_domain;return r; }
    precise float v353 = v352/v350; // F681
    if (!qcm_f586p_finite(v353)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v354 = clamp(v353,0.0,1.0); // F682
    if (!qcm_f586p_finite(v354)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v355 = v354*2.0; // F683
    if (!qcm_f586p_finite(v355)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v356 = 3.0-v355; // F684
    if (!qcm_f586p_finite(v356)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v357 = v355*v354; // F685
    if (!qcm_f586p_finite(v357)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v358 = v357*v356; // F686
    if (!qcm_f586p_finite(v358)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v359 = v358+(-1.0); // F687
    if (!qcm_f586p_finite(v359)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v360 = abs(v359); // F688
    if (!qcm_f586p_finite(v360)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v361 = 1.0-v360; // F689
    if (!qcm_f586p_finite(v361)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v364 = float(v310); // F692
    if (!qcm_f586p_finite(v364)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v365 = camera8zw.value.x*v364; // F693
    if (!qcm_f586p_finite(v365)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v368 = scene504z.value*8.0; // F696
    if (!qcm_f586p_finite(v368)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v369 = floor(v368); // F697
    if (!qcm_f586p_finite(v369)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v370 = v369*asfloat(0x3e9df5f1u); // F698
    if (!qcm_f586p_finite(v370)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v371 = frac(v370); // F699
    if (!qcm_f586p_finite(v371)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v372 = v371*v369; // F700
    if (!qcm_f586p_finite(v372)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v373 = v345*asfloat(0x3ecccccdu); // F701
    if (!qcm_f586p_finite(v373)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v374 = 1.0-v373; // F702
    if (!qcm_f586p_finite(v374)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v377 = scene504z.value*4.0; // F705
    if (!qcm_f586p_finite(v377)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v378 = floor(v377); // F706
    if (!qcm_f586p_finite(v378)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v379 = v345*0.5; // F707
    if (!qcm_f586p_finite(v379)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v380 = 1.0-v379; // F708
    if (!qcm_f586p_finite(v380)) { r.issues=qcm_f586p_nonfinite;return r; }
    precise float v569 = 0.0;
    if (v345>scene22.value.w) {
        precise float v382 = v365*12.0; // F712
        if (!qcm_f586p_finite(v382)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v383 = scene22.value.y*v382; // F713
        if (!qcm_f586p_finite(v383)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v384 = floor(v383); // F714
        if (!qcm_f586p_finite(v384)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v385 = v384*asfloat(0x3f0df6f8u); // F715
        if (!qcm_f586p_finite(v385)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v386 = frac(v385); // F716
        if (!qcm_f586p_finite(v386)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v387 = v386*v384; // F717
        if (!qcm_f586p_finite(v387)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v388 = v387+1.0; // F718
        if (!qcm_f586p_finite(v388)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v389 = v384+asfloat(0x3e9df5f1u); // F719
        if (!qcm_f586p_finite(v389)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v390 = v388*v389; // F720
        if (!qcm_f586p_finite(v390)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v391 = frac(v390); // F721
        if (!qcm_f586p_finite(v391)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v392 = v391*2.0; // F722
        if (!qcm_f586p_finite(v392)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v393 = v392+1.0; // F723
        if (!qcm_f586p_finite(v393)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v394 = v382/v393; // F724
        if (!qcm_f586p_finite(v394)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v395 = floor(v394); // F725
        if (!qcm_f586p_finite(v395)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v396 = scene504z.value*3.0; // F726
        if (!qcm_f586p_finite(v396)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v397 = floor(v396); // F727
        if (!qcm_f586p_finite(v397)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v398 = v395*asfloat(0x3f0df6f8u); // F728
        if (!qcm_f586p_finite(v398)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v399 = frac(v398); // F729
        if (!qcm_f586p_finite(v399)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v400 = v399*v395; // F730
        if (!qcm_f586p_finite(v400)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v401 = v400+v397; // F731
        if (!qcm_f586p_finite(v401)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v402 = v397*asfloat(0x3e9df5f1u); // F732
        if (!qcm_f586p_finite(v402)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v403 = frac(v402); // F733
        if (!qcm_f586p_finite(v403)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v404 = v403*v397; // F734
        if (!qcm_f586p_finite(v404)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v405 = v404+v395; // F735
        if (!qcm_f586p_finite(v405)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v406 = v405*v401; // F736
        if (!qcm_f586p_finite(v406)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v407 = frac(v406); // F737
        if (!qcm_f586p_finite(v407)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v409 = select(v407<v374, 0.0, 0.5); // F739
        if (!qcm_f586p_finite(v409)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v410 = v365*48.0; // F740
        if (!qcm_f586p_finite(v410)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v411 = scene22.value.y*v410; // F741
        if (!qcm_f586p_finite(v411)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v412 = floor(v411); // F742
        if (!qcm_f586p_finite(v412)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v413 = v412*asfloat(0x3f0df6f8u); // F743
        if (!qcm_f586p_finite(v413)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v414 = frac(v413); // F744
        if (!qcm_f586p_finite(v414)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v415 = v414*v412; // F745
        if (!qcm_f586p_finite(v415)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v416 = v415+2.0; // F746
        if (!qcm_f586p_finite(v416)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v417 = v412+asfloat(0x3f9df5f1u); // F747
        if (!qcm_f586p_finite(v417)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v418 = v416*v417; // F748
        if (!qcm_f586p_finite(v418)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v419 = frac(v418); // F749
        if (!qcm_f586p_finite(v419)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v420 = v419*3.0; // F750
        if (!qcm_f586p_finite(v420)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v421 = v420+1.0; // F751
        if (!qcm_f586p_finite(v421)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v422 = v410/v421; // F752
        if (!qcm_f586p_finite(v422)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v423 = floor(v422); // F753
        if (!qcm_f586p_finite(v423)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v424 = scene504z.value*5.0; // F754
        if (!qcm_f586p_finite(v424)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v425 = floor(v424); // F755
        if (!qcm_f586p_finite(v425)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v426 = v423*asfloat(0x3f0df6f8u); // F756
        if (!qcm_f586p_finite(v426)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v427 = frac(v426); // F757
        if (!qcm_f586p_finite(v427)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v428 = v427*v423; // F758
        if (!qcm_f586p_finite(v428)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v429 = v428+v425; // F759
        if (!qcm_f586p_finite(v429)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v430 = v425*asfloat(0x3e9df5f1u); // F760
        if (!qcm_f586p_finite(v430)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v431 = frac(v430); // F761
        if (!qcm_f586p_finite(v431)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v432 = v431*v425; // F762
        if (!qcm_f586p_finite(v432)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v433 = v432+v423; // F763
        if (!qcm_f586p_finite(v433)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v434 = v433*v429; // F764
        if (!qcm_f586p_finite(v434)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v435 = frac(v434); // F765
        if (!qcm_f586p_finite(v435)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v437 = select(v435<v380, 0.0, asfloat(0x3e99999au)); // F767
        if (!qcm_f586p_finite(v437)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v438 = v437+v409; // F768
        if (!qcm_f586p_finite(v438)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v439 = scene22.value.y*192.0; // F769
        if (!qcm_f586p_finite(v439)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v440 = v439*v365; // F770
        if (!qcm_f586p_finite(v440)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v441 = floor(v440); // F771
        if (!qcm_f586p_finite(v441)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v442 = v441*asfloat(0x3f0df6f8u); // F772
        if (!qcm_f586p_finite(v442)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v443 = frac(v442); // F773
        if (!qcm_f586p_finite(v443)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v444 = v443*v441; // F774
        if (!qcm_f586p_finite(v444)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v445 = v444+v369; // F775
        if (!qcm_f586p_finite(v445)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v446 = v441+v372; // F776
        if (!qcm_f586p_finite(v446)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v447 = v445*v446; // F777
        if (!qcm_f586p_finite(v447)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v448 = frac(v447); // F778
        if (!qcm_f586p_finite(v448)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v449 = v345*asfloat(0x3f333333u); // F779
        if (!qcm_f586p_finite(v449)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v450 = 1.0-v449; // F780
        if (!qcm_f586p_finite(v450)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v452 = select(v448<v450, 0.0, asfloat(0x3e4ccccdu)); // F782
        if (!qcm_f586p_finite(v452)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v453 = v438+v452; // F783
        if (!qcm_f586p_finite(v453)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v454 = v349*4.0; // F784
        if (!qcm_f586p_finite(v454)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v455 = v454*scene22.value.z; // F785
        if (!qcm_f586p_finite(v455)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v456 = floor(v455); // F786
        if (!qcm_f586p_finite(v456)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v457 = v365*10.0; // F787
        if (!qcm_f586p_finite(v457)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v458 = v378+v457; // F788
        if (!qcm_f586p_finite(v458)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v459 = v456*asfloat(0x3f0df6f8u); // F789
        if (!qcm_f586p_finite(v459)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v460 = frac(v459); // F790
        if (!qcm_f586p_finite(v460)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v461 = v460*v456; // F791
        if (!qcm_f586p_finite(v461)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v462 = v461+v458; // F792
        if (!qcm_f586p_finite(v462)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v463 = v458*asfloat(0x3e9df5f1u); // F793
        if (!qcm_f586p_finite(v463)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v464 = frac(v463); // F794
        if (!qcm_f586p_finite(v464)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v465 = v464*v458; // F795
        if (!qcm_f586p_finite(v465)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v466 = v465+v456; // F796
        if (!qcm_f586p_finite(v466)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v467 = v466*v462; // F797
        if (!qcm_f586p_finite(v467)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v468 = frac(v467); // F798
        if (!qcm_f586p_finite(v468)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v470 = select(v468<asfloat(0x3e99999au), 0.0, 1.0); // F800
        if (!qcm_f586p_finite(v470)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v471 = v470*v453; // F801
        if (!qcm_f586p_finite(v471)) { r.issues=qcm_f586p_nonfinite;return r; }
        v569=v471;
    } else {
        precise float v473 = v349*128.0; // F805
        if (!qcm_f586p_finite(v473)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v474 = floor(v473); // F806
        if (!qcm_f586p_finite(v474)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v475 = v474*asfloat(0x3f0df6f8u); // F807
        if (!qcm_f586p_finite(v475)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v476 = frac(v475); // F808
        if (!qcm_f586p_finite(v476)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v477 = v476*v474; // F809
        if (!qcm_f586p_finite(v477)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v478 = v477+v369; // F810
        if (!qcm_f586p_finite(v478)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v479 = v474+v372; // F811
        if (!qcm_f586p_finite(v479)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v480 = v478*v479; // F812
        if (!qcm_f586p_finite(v480)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v481 = frac(v480); // F813
        if (!qcm_f586p_finite(v481)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v483 = select(v481<v374, 0.0, 1.0); // F815
        if (!qcm_f586p_finite(v483)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v484 = v474*7.0; // F816
        if (!qcm_f586p_finite(v484)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v485 = scene504z.value*12.0; // F817
        if (!qcm_f586p_finite(v485)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v486 = floor(v485); // F818
        if (!qcm_f586p_finite(v486)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v487 = v474*asfloat(0x40787032u); // F819
        if (!qcm_f586p_finite(v487)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v488 = frac(v487); // F820
        if (!qcm_f586p_finite(v488)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v489 = v488*v484; // F821
        if (!qcm_f586p_finite(v489)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v490 = v489+v486; // F822
        if (!qcm_f586p_finite(v490)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v491 = v486*asfloat(0x3e9df5f1u); // F823
        if (!qcm_f586p_finite(v491)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v492 = frac(v491); // F824
        if (!qcm_f586p_finite(v492)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v493 = v492*v486; // F825
        if (!qcm_f586p_finite(v493)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v494 = v493+v484; // F826
        if (!qcm_f586p_finite(v494)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v495 = v494*v490; // F827
        if (!qcm_f586p_finite(v495)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v496 = frac(v495); // F828
        if (!qcm_f586p_finite(v496)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v497 = v496*v483; // F829
        if (!qcm_f586p_finite(v497)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v498 = v497*asfloat(0x3e19999au); // F830
        if (!qcm_f586p_finite(v498)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v499 = v498+v365; // F831
        if (!qcm_f586p_finite(v499)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v500 = v499*scene22.value.y; // F832
        if (!qcm_f586p_finite(v500)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v501 = v500*24.0; // F833
        if (!qcm_f586p_finite(v501)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v502 = scene22.value.z*v349; // F834
        if (!qcm_f586p_finite(v502)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v503 = v502*18.0; // F835
        if (!qcm_f586p_finite(v503)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v504 = floor(v501); // F836
        if (!qcm_f586p_finite(v504)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v505 = floor(v503); // F837
        if (!qcm_f586p_finite(v505)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v506 = v504+v378; // F838
        if (!qcm_f586p_finite(v506)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v507 = v505+v378; // F839
        if (!qcm_f586p_finite(v507)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v508 = v506*asfloat(0x3f0df6f8u); // F840
        if (!qcm_f586p_finite(v508)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v509 = frac(v508); // F841
        if (!qcm_f586p_finite(v509)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v510 = v509*v506; // F842
        if (!qcm_f586p_finite(v510)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v511 = v510+v507; // F843
        if (!qcm_f586p_finite(v511)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v512 = v507*asfloat(0x3e9df5f1u); // F844
        if (!qcm_f586p_finite(v512)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v513 = frac(v512); // F845
        if (!qcm_f586p_finite(v513)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v514 = v513*v507; // F846
        if (!qcm_f586p_finite(v514)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v515 = v514+v506; // F847
        if (!qcm_f586p_finite(v515)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v516 = v515*v511; // F848
        if (!qcm_f586p_finite(v516)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v517 = frac(v516); // F849
        if (!qcm_f586p_finite(v517)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v518 = v345*asfloat(0x3e99999au); // F850
        if (!qcm_f586p_finite(v518)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v519 = 1.0-v518; // F851
        if (!qcm_f586p_finite(v519)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v521 = select(v517<v519, 0.0, asfloat(0x3f19999au)); // F853
        if (!qcm_f586p_finite(v521)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v522 = v500*72.0; // F854
        if (!qcm_f586p_finite(v522)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v523 = v502*48.0; // F855
        if (!qcm_f586p_finite(v523)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v524 = floor(v522); // F856
        if (!qcm_f586p_finite(v524)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v525 = floor(v523); // F857
        if (!qcm_f586p_finite(v525)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v526 = scene504z.value*6.0; // F858
        if (!qcm_f586p_finite(v526)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v527 = floor(v526); // F859
        if (!qcm_f586p_finite(v527)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v528 = v527+v524; // F860
        if (!qcm_f586p_finite(v528)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v529 = v527+v525; // F861
        if (!qcm_f586p_finite(v529)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v530 = v528*asfloat(0x3f0df6f8u); // F862
        if (!qcm_f586p_finite(v530)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v531 = frac(v530); // F863
        if (!qcm_f586p_finite(v531)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v532 = v528*v531; // F864
        if (!qcm_f586p_finite(v532)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v533 = v532+v529; // F865
        if (!qcm_f586p_finite(v533)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v534 = v529*asfloat(0x3e9df5f1u); // F866
        if (!qcm_f586p_finite(v534)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v535 = frac(v534); // F867
        if (!qcm_f586p_finite(v535)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v536 = v535*v529; // F868
        if (!qcm_f586p_finite(v536)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v537 = v536+v528; // F869
        if (!qcm_f586p_finite(v537)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v538 = v537*v533; // F870
        if (!qcm_f586p_finite(v538)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v539 = frac(v538); // F871
        if (!qcm_f586p_finite(v539)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v541 = select(v539<v380, 0.0, asfloat(0x3e99999au)); // F873
        if (!qcm_f586p_finite(v541)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v542 = v500*192.0; // F874
        if (!qcm_f586p_finite(v542)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v543 = v502*144.0; // F875
        if (!qcm_f586p_finite(v543)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v544 = floor(v542); // F876
        if (!qcm_f586p_finite(v544)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v545 = floor(v543); // F877
        if (!qcm_f586p_finite(v545)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v546 = scene504z.value*10.0; // F878
        if (!qcm_f586p_finite(v546)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v547 = floor(v546); // F879
        if (!qcm_f586p_finite(v547)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v548 = v547+v544; // F880
        if (!qcm_f586p_finite(v548)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v549 = v547+v545; // F881
        if (!qcm_f586p_finite(v549)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v550 = v548*asfloat(0x3f0df6f8u); // F882
        if (!qcm_f586p_finite(v550)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v551 = frac(v550); // F883
        if (!qcm_f586p_finite(v551)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v552 = v548*v551; // F884
        if (!qcm_f586p_finite(v552)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v553 = v552+v549; // F885
        if (!qcm_f586p_finite(v553)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v554 = v549*asfloat(0x3e9df5f1u); // F886
        if (!qcm_f586p_finite(v554)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v555 = frac(v554); // F887
        if (!qcm_f586p_finite(v555)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v556 = v555*v549; // F888
        if (!qcm_f586p_finite(v556)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v557 = v556+v548; // F889
        if (!qcm_f586p_finite(v557)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v558 = v557*v553; // F890
        if (!qcm_f586p_finite(v558)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v559 = frac(v558); // F891
        if (!qcm_f586p_finite(v559)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v560 = v345*asfloat(0x3f19999au); // F892
        if (!qcm_f586p_finite(v560)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v561 = 1.0-v560; // F893
        if (!qcm_f586p_finite(v561)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v563 = select(v559<v561, 0.0, asfloat(0x3dcccccdu)); // F895
        if (!qcm_f586p_finite(v563)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v564 = v497*0.5; // F896
        if (!qcm_f586p_finite(v564)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v565 = v521+v564; // F897
        if (!qcm_f586p_finite(v565)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v566 = v565+v541; // F898
        if (!qcm_f586p_finite(v566)) { r.issues=qcm_f586p_nonfinite;return r; }
        precise float v567 = v566+v563; // F899
        if (!qcm_f586p_finite(v567)) { r.issues=qcm_f586p_nonfinite;return r; }
        v569=v567;
    }
    precise float v570 = clamp(v569,0.0,1.0);
    precise float v571 = v570*v361;
    r.issues=qcm_f586p_gate(scene21.gate);if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite4(scene21.value)||!qcm_f586p_finite(v571)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v577 = v571*scene21.value.w;
    if (!qcm_f586p_finite(v577)) {r.issues=qcm_f586p_nonfinite;return r;}
    r.rgb579=scene21.value.xyz;r.weight582=v577;r.computed=1u;return r;
}

// F419..422/F538..599. selfvis78 is SELFVIS0.xyz, never mesh/OBJECT/material normal.
// scene134/135/136 define the original reconstruction basis; their coordinate frame is a caller fact.
// builtin_w112 is SV_Position.w (reciprocal clip W), not clip W or model position.
qcm_F586PFrame qcm_f586p_frame(qcm_F586PVec2 pixel110_111, qcm_F586PScalar camera9x, qcm_F586PVec3 selfvis78, qcm_F586PWord front, qcm_F586PVec2 camera8zw, qcm_F586PVec3 scene134, qcm_F586PVec3 scene135, qcm_F586PVec3 scene136, qcm_F586PScalar builtin_w112) {
    qcm_F586PFrame r = (qcm_F586PFrame)0;
    r.issues=qcm_f586p_gate(pixel110_111.gate)|qcm_f586p_gate(camera9x.gate)|qcm_f586p_gate(selfvis78.gate)|
        qcm_f586p_gate(front.gate)|qcm_f586p_gate(camera8zw.gate)|qcm_f586p_gate(scene134.gate)|
        qcm_f586p_gate(scene135.gate)|qcm_f586p_gate(scene136.gate)|qcm_f586p_gate(builtin_w112.gate);
    if (r.issues!=0u) {return r;}
    if (front.value>1u) {r.issues=qcm_f586p_domain;return r;}
    if (!qcm_f586p_finite2(pixel110_111.value)||!qcm_f586p_finite(camera9x.value)||!qcm_f586p_finite3(selfvis78.value)||
        !qcm_f586p_finite2(camera8zw.value)||!qcm_f586p_finite3(scene134.value)||!qcm_f586p_finite3(scene135.value)||
        !qcm_f586p_finite3(scene136.value)||!qcm_f586p_finite(builtin_w112.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v123 = camera9x.value*pixel110_111.value.x;precise float v124 = camera9x.value*pixel110_111.value.y;
    precise float v210 = select(front.value!=0u, 1.0, -1.0);
    precise float v228 = selfvis78.value.x*v210;precise float v229 = selfvis78.value.y*v210;precise float v230 = selfvis78.value.z*v210;
    precise float v231 = v228*v228;precise float v232 = v229*v229;precise float v233 = v232+v231;
    precise float v234 = v230*v230;precise float v235 = v233+v234;
    if (!qcm_f586p_finite(v123)||!qcm_f586p_finite(v124)||!qcm_f586p_finite(v231)||!qcm_f586p_finite(v232)||
        !qcm_f586p_finite(v233)||!qcm_f586p_finite(v234)||!qcm_f586p_finite(v235)) {r.issues=qcm_f586p_nonfinite;return r;}
    precise float v236 = sqrt(v235);
    if (!qcm_f586p_finite(v236)) {r.issues=qcm_f586p_nonfinite;return r;}
    if (v236!=0.0) {
        precise float v239 = dot(float3(v228, v229, v230),float3(v228, v229, v230));
        if (!qcm_f586p_finite(v239)) {r.issues=qcm_f586p_nonfinite;return r;}
        if (v239<=0.0) {r.issues=qcm_f586p_domain;return r;}
        precise float v240 = rsqrt(v239);
        precise float v241 = v240*v228;precise float v242 = v240*v229;precise float v243 = v240*v230;
        if (!qcm_f586p_finite(v240)||!qcm_f586p_finite3(float3(v241, v242, v243))) {r.issues=qcm_f586p_nonfinite;return r;}
        r.selfvis245=float3(v241, v242, v243);
    }
    // The zero vector is an actual original phi, not a normal repair/fallback.
    precise float v251 = camera8zw.value.x*v123;precise float v252 = v251*2.0;
    precise float v253 = camera8zw.value.y*v124;precise float v254 = v253*2.0;
    precise float v255 = 1.0-v252;precise float v256 = 1.0-v254;
    precise float v261 = scene134.value.x*v255;precise float v262 = scene134.value.y*v255;precise float v263 = scene134.value.z*v255;
    precise float v268 = scene135.value.x*v256;precise float v269 = scene135.value.y*v256;precise float v270 = scene135.value.z*v256;
    precise float v275 = scene136.value.x+v261;precise float v276 = v275+v268;
    precise float v277 = scene136.value.y+v262;precise float v278 = v277+v269;
    precise float v279 = scene136.value.z+v263;precise float v280 = v279+v270;
    precise float v281 = v276*builtin_w112.value;precise float v282 = (-0.0)-v281;
    precise float v283 = v278*builtin_w112.value;precise float v284 = (-0.0)-v283;precise float v285 = v280*builtin_w112.value;
    if (!qcm_f586p_finite4(float4(v251, v252, v253, v254))||!qcm_f586p_finite2(float2(v255, v256))||
        !qcm_f586p_finite3(float3(v261, v262, v263))||!qcm_f586p_finite3(float3(v268, v269, v270))||
        !qcm_f586p_finite3(float3(v275, v277, v279))||!qcm_f586p_finite3(float3(v276, v278, v280))||
        !qcm_f586p_finite3(float3(v281, v283, v285))||!qcm_f586p_finite2(float2(v282, v284))) {
        r.issues=qcm_f586p_nonfinite;return r;}
    r.scaled_pixel123_124=float2(v123, v124);r.classification_uv251_253=float2(v251, v253);
    r.position281_283_285=float3(v281, v283, v285);r.position282_284_285=float3(v282, v284, v285);
    r.computed=1u;return r;
}

// F536..537/F919..949. The signed comparison is original SH_RED.x(%89), not COLOR.y.
// The sample request names global t81 space2, not the material resource81 byte argument.
qcm_F586PClassPlan qcm_f586p_class_plan(qcm_F586PScalar sh_red_x89, qcm_F586PScalar camera5x, qcm_F586PWord scene24x, qcm_F586PFrame frame) {
    qcm_F586PClassPlan r = (qcm_F586PClassPlan)0;
    r.issues=qcm_f586p_gate(sh_red_x89.gate)|qcm_f586p_gate(camera5x.gate)|qcm_f586p_gate(scene24x.gate)|frame.issues;
    if (frame.computed!=1u && r.issues==0u) {r.issues=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    if (!qcm_f586p_finite(sh_red_x89.value)||!qcm_f586p_finite(camera5x.value)) {r.issues=qcm_f586p_nonfinite;return r;}
    bool v226 = sh_red_x89.value<=(-0.0);precise float v227 = abs(sh_red_x89.value);
    if (!qcm_f586p_finite(v227)) {r.issues=qcm_f586p_nonfinite;return r;}
    uint v586 = select(camera5x.value!=0.0, 64u, 0u);uint v587 = v586|256u;
    r.flags588=select(v226, v587, v586);
    r.scene24_mid2=scene24x.value&12u;r.scene24_low2=scene24x.value&3u;
    r.needs_t81=r.scene24_mid2==4u && r.scene24_low2!=0u;
    r.uv251_253=frame.classification_uv251_253;r.computed=1u;return r;
}
qcm_F586PClass qcm_f586p_class_finish(qcm_F586PClassPlan plan, qcm_F586PScalar t81_r598, qcm_F586PScalar scene348x) {
    qcm_F586PClass r = (qcm_F586PClass)0;r.issues=plan.issues;
    if (plan.computed!=1u && r.issues==0u) {r.issues=qcm_f586p_qualification;}
    if (r.issues!=0u) {return r;}
    bool v607 = plan.scene24_mid2!=4u && plan.scene24_low2!=0u;
    if (plan.needs_t81) {
        r.issues=qcm_f586p_gate(t81_r598.gate)|qcm_f586p_gate(scene348x.gate);if (r.issues!=0u) {return r;}
        if (!qcm_f586p_finite(t81_r598.value)||!qcm_f586p_finite(scene348x.value)) {r.issues=qcm_f586p_nonfinite;return r;}
        precise float v599 = 1.0-t81_r598.value;
        if (!qcm_f586p_finite(v599)) {r.issues=qcm_f586p_nonfinite;return r;}
        v607=v599<scene348x.value;
    }
    r.flags634=select(v607, 1u, 0u)|plan.flags588;r.classified607=v607;r.computed=1u;return r;
}