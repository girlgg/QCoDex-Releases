float2 qcm_ps582_e_half2(uint word) { return float2(f16tof32(word & 65535u), f16tof32(word >> 16u)); }
// Private registered own PS582 finite E-prefix leaf; wet caller composes its result.
// PS DXBC 58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// F = physical lines of text SHA38a1e21a...143c807a; this is not native bit conformity.
// No resources, entry point, derivatives, default readiness, RT0/RT1 or renderer effects.

static const uint qcm_ps582_e_MISSING = 1u;
static const uint qcm_ps582_e_UNQUALIFIED = 2u;
static const uint qcm_ps582_e_ORIGIN = 4u;
static const uint qcm_ps582_e_NONFINITE = 8u;
static const uint qcm_ps582_e_DOMAIN = 16u;
static const uint qcm_ps582_e_PROFILE = 32u;
static const uint qcm_ps582_e_UNSUPPORTED = 64u;
static const uint qcm_ps582_e_UPSTREAM = 128u;

struct qcm_ps582_e_Gate { uint provided; uint qualified; uint origin; };
qcm_ps582_e_Gate qcm_ps582_e_Gate_make(uint provided, uint qualified, uint origin) { qcm_ps582_e_Gate result_struct = {provided, qualified, origin}; return result_struct; }
struct qcm_ps582_e_Word { uint value; qcm_ps582_e_Gate gate; };
qcm_ps582_e_Word qcm_ps582_e_Word_make(uint value, qcm_ps582_e_Gate gate) { qcm_ps582_e_Word result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_e_Scalar { float value; qcm_ps582_e_Gate gate; };
qcm_ps582_e_Scalar qcm_ps582_e_Scalar_make(float value, qcm_ps582_e_Gate gate) { qcm_ps582_e_Scalar result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_e_Vec2 { float2 value; qcm_ps582_e_Gate gate; };
qcm_ps582_e_Vec2 qcm_ps582_e_Vec2_make(float2 value, qcm_ps582_e_Gate gate) { qcm_ps582_e_Vec2 result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_e_Vec3 { float3 value; qcm_ps582_e_Gate gate; };
qcm_ps582_e_Vec3 qcm_ps582_e_Vec3_make(float3 value, qcm_ps582_e_Gate gate) { qcm_ps582_e_Vec3 result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_e_Vec4 { float4 value; qcm_ps582_e_Gate gate; };
qcm_ps582_e_Vec4 qcm_ps582_e_Vec4_make(float4 value, qcm_ps582_e_Gate gate) { qcm_ps582_e_Vec4 result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_e_BoolResult { uint issues; uint computed; uint enabled; };
struct qcm_ps582_e_RgbResult { uint issues; uint computed; float3 rgb; };
struct qcm_ps582_e_PairResult { uint issues; uint computed; float3 rgb; float3 emission; };

struct qcm_ps582_e_ProfileInput {
    uint4 c8;
    uint2 flags_exec;
    uint packed176;
    uint packed180;
    uint4 material72;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_e_ProfileInput qcm_ps582_e_ProfileInput_make(uint4 c8, uint2 flags_exec, uint packed176, uint packed180, uint4 material72, qcm_ps582_e_Gate gate) { qcm_ps582_e_ProfileInput result_struct = {c8, flags_exec, packed176, packed180, material72, gate}; return result_struct; }
struct qcm_ps582_e_Profile {
    uint issues; uint computed; uint prefix_y;
    uint packed176; uint packed180; uint4 material72;
};
struct qcm_ps582_e_Selected {
    // Exact bit patterns of phi %190/%191/%192/%193, not numeric U32 casts.
    uint4 words;
    uint index162;
    uint mask173;
    uint word176;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_e_Selected qcm_ps582_e_Selected_make(uint4 words, uint index162, uint mask173, uint word176, qcm_ps582_e_Gate gate) { qcm_ps582_e_Selected result_struct = {words, index162, mask173, word176, gate}; return result_struct; }
struct qcm_ps582_e_Screen {
    uint issues; uint computed;
    float2 scaled_xy; float2 code81_uv;
    uint prelude_required; uint2 prelude_pixel;
};
struct qcm_ps582_e_Class600Plan {
    uint issues; uint computed;
    uint sample_required; uint otherwise_enabled; float2 uv;
};

// 1 = explicitly authored original-semantic preview endpoint;
// 2 = documented own source producer/snapshot endpoint. Neither grants OriginalGPU.
uint qcm_ps582_e_gate(qcm_ps582_e_Gate g) {
    uint i = 0u;
    if ((g.provided != 1u)) { i = i | qcm_ps582_e_MISSING; }
    if ((g.qualified != 1u)) { i = i | qcm_ps582_e_UNQUALIFIED; }
    if ((g.origin != 1u && g.origin != 2u)) { i = i | qcm_ps582_e_ORIGIN; }
    return i;
}
bool qcm_ps582_e_finite(float v) {
    return (asuint(v) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_ps582_e_finite2(float2 v) {
    return all((asuint(v) & ((uint2)(0x7f800000u))) != ((uint2)(0x7f800000u)));
}
bool qcm_ps582_e_finite3(float3 v) {
    return all((asuint(v) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}
bool qcm_ps582_e_finite4(float4 v) {
    return all((asuint(v) & ((uint4)(0x7f800000u))) != ((uint4)(0x7f800000u)));
}
// Same narrow half domain as own149: signed normal or signed zero; no denormal expansion.
uint qcm_ps582_e_half_issues(uint h) {
    uint e = h & 0x7c00u;
    if ((e == 0x7c00u)) { return qcm_ps582_e_NONFINITE; }
    if ((e == 0u && (h & 0x3ffu) != 0u)) { return qcm_ps582_e_DOMAIN; }
    return 0u;
}
uint3 qcm_ps582_e_packed_halfwords(uint w) {
    // F1179..1186, F3366..3374: last <<5 has nuw/nsw (input <=1023).
    uint xr = w << 4u;
    uint xg = w >> 7u;
    uint xb = w >> 22u;
    return uint3(xr & 32752u, xg & 32752u, xb << 5u);
}

qcm_ps582_e_Profile qcm_ps582_e_profile(qcm_ps582_e_ProfileInput p) {
    qcm_ps582_e_Profile r = (qcm_ps582_e_Profile)0;
    r.issues = qcm_ps582_e_gate(p.gate);
    if ((r.issues != 0u)) { return r; }
    // Native E-prefix branch, not captured instance identity. Fresh PS582 DXIL:
    // %710 is EXEC bit13 clear, %1161 is FLAGS==0. This leaf implements
    // %710=false/%1161=false, emission bit9, bit20-clear and EXEC24-clear.
    // Packed coefficients and material72 remain current file values; their
    // finite/domain checks execute in the consuming formulas below.
    if (((p.flags_exec.x & (512u | 1048576u)) != 512u
        || (p.flags_exec.y & (8192u | 16777216u)) != 8192u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED;
        return r;
    }
    r.prefix_y = p.c8.y;
    r.packed176 = p.packed176;
    r.packed180 = p.packed180;
    r.material72 = p.material72;
    r.computed = 1u;
    return r;
}

qcm_ps582_e_BoolResult qcm_ps582_e_class197(qcm_ps582_e_Selected s) {
    qcm_ps582_e_BoolResult r = (qcm_ps582_e_BoolResult)0;
    r.issues = qcm_ps582_e_gate(s.gate);
    if ((r.issues != 0u)) { return r; }
    // F502..505: the shift is bounded by &31 for every source U32 index.
    uint index = s.index162 & 31u;
    uint one_bit = 1u << index;
    r.enabled = select((s.mask173 & one_bit) != 0u, 1u, 0u);
    r.computed = 1u;
    return r;
}

qcm_ps582_e_Screen qcm_ps582_e_screen(qcm_ps582_e_Profile p, qcm_ps582_e_Selected s,
    qcm_ps582_e_Vec2 fragment_xy, qcm_ps582_e_Scalar camera9_x,
    qcm_ps582_e_Vec2 camera8_zw) {
    qcm_ps582_e_Screen r = (qcm_ps582_e_Screen)0;
    r.issues = p.issues | qcm_ps582_e_gate(s.gate) | qcm_ps582_e_gate(fragment_xy.gate)
        | qcm_ps582_e_gate(camera9_x.gate) | qcm_ps582_e_gate(camera8_zw.gate);
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite2(fragment_xy.value) || !qcm_ps582_e_finite(camera9_x.value)
        || !qcm_ps582_e_finite2(camera8_zw.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // F410..413 then F553..556, F506..508 then F606..613.
    precise float x116 = camera9_x.value * fragment_xy.value.x;
    precise float y117 = camera9_x.value * fragment_xy.value.y;
    precise float u244 = camera8_zw.value.x * x116;
    precise float v246 = camera8_zw.value.y * y117;
    if ((!qcm_ps582_e_finite2(float2(x116, y117)) || !qcm_ps582_e_finite2(float2(u244, v246)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    uint low198 = s.word176 & 255u;
    precise float as199 = float(low198);
    uint as200 = uint(as199); // Exactly [0,255], representable in both conversions.
    bool class295 = (as200 & 6u) == 6u;
    bool prelude = class295 && ((p.prefix_y & 32u) != 0u);
    if ((prelude)) {
        // F617..618 original fptoui is executed even if scene20 later suppresses E lerp.
        if ((x116 < 0.0 || y117 < 0.0 || x116 >= 4294967296.0 || y117 >= 4294967296.0)) {
            r.issues = qcm_ps582_e_DOMAIN; return r;
        }
        r.prelude_pixel = uint2(uint(x116), uint(y117));
    }
    r.scaled_xy = float2(x116, y117);
    r.code81_uv = float2(u244, v246);
    r.prelude_required = select(prelude, 1u, 0u);
    r.computed = 1u;
    return r;
}

qcm_ps582_e_Class600Plan qcm_ps582_e_class600_plan(qcm_ps582_e_Screen screen, qcm_ps582_e_Word scene24_x) {
    qcm_ps582_e_Class600Plan r = (qcm_ps582_e_Class600Plan)0;
    r.issues = screen.issues | qcm_ps582_e_gate(scene24_x.gate);
    if ((screen.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // F918..923 and F934..940. This is code t81,space2, NOT material resource81.
    uint a584 = scene24_x.value & 12u;
    bool mode587 = (scene24_x.value & 3u) != 0u;
    r.sample_required = select((a584 == 4u) && mode587, 1u, 0u);
    r.otherwise_enabled = select((a584 != 4u) && mode587, 1u, 0u);
    r.uv = screen.code81_uv;
    r.computed = 1u;
    return r;
}
qcm_ps582_e_BoolResult qcm_ps582_e_class600(qcm_ps582_e_Class600Plan plan, qcm_ps582_e_Scalar code81_r,
    qcm_ps582_e_Scalar scene348_x) {
    qcm_ps582_e_BoolResult r = (qcm_ps582_e_BoolResult)0;
    r.issues = plan.issues;
    if ((plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((plan.sample_required == 1u)) {
        r.issues = qcm_ps582_e_gate(code81_r.gate) | qcm_ps582_e_gate(scene348_x.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite(code81_r.value) || !qcm_ps582_e_finite(scene348_x.value))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        // F926..931: caller supplies same-plan t81/s3/LOD0 actual R or labeled semantic sample.
        precise float inverse592 = 1.0 - code81_r.value;
        if ((!qcm_ps582_e_finite(inverse592))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        r.enabled = select(inverse592 < scene348_x.value, 1u, 0u);
    } else { r.enabled = plan.otherwise_enabled; }
    r.computed = 1u;
    return r;
}

qcm_ps582_e_RgbResult qcm_ps582_e_coefficient(qcm_ps582_e_Profile p, qcm_ps582_e_Selected s,
    qcm_ps582_e_BoolResult class197, qcm_ps582_e_Scalar scene30_x) {
    qcm_ps582_e_RgbResult r = (qcm_ps582_e_RgbResult)0;
    r.issues = p.issues | class197.issues | qcm_ps582_e_gate(s.gate) | qcm_ps582_e_gate(scene30_x.gate);
    if ((p.computed != 1u || class197.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(scene30_x.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    uint3 h = qcm_ps582_e_packed_halfwords(p.packed176);
    r.issues = qcm_ps582_e_half_issues(h.x) | qcm_ps582_e_half_issues(h.y) | qcm_ps582_e_half_issues(h.z);
    if ((r.issues != 0u)) { return r; }
    precise float raw800 = qcm_ps582_e_half2(h.x).x;
    precise float raw803 = qcm_ps582_e_half2(h.y).x;
    precise float raw806 = qcm_ps582_e_half2(h.z).x;
    precise float base809 = scene30_x.value * raw800;
    precise float base810 = scene30_x.value * raw803;
    precise float base811 = scene30_x.value * raw806;
    precise float3 e = float3(base809, base810, base811);
    if ((!qcm_ps582_e_finite3(e))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((class197.enabled == 1u)) {
        uint half814 = s.words.w & 65535u;
        r.issues = qcm_ps582_e_half_issues(half814);
        if ((r.issues != 0u)) { return r; }
        // F1196..1221. Exact static own record+72 xyzw is transported, NOT defaulted.
        precise float alpha815 = qcm_ps582_e_half2(half814).x;
        precise float4 record817 = asfloat(p.material72);
        precise float amount820 = record817.w * alpha815;
        precise float add827 = amount820 * record817.x;
        precise float add828 = amount820 * record817.y;
        precise float add829 = amount820 * record817.z;
        precise float sum830 = add827 + base809;
        precise float sum831 = add828 + base810;
        precise float sum832 = add829 + base811;
        if ((!qcm_ps582_e_finite(amount820) || !qcm_ps582_e_finite3(float3(add827, add828, add829))
            || !qcm_ps582_e_finite3(float3(sum830, sum831, sum832)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        e = float3(sum830, sum831, sum832);
    }
    // F1248..1286: exact EXEC bit24 clear; %895..897 preserve %834..836.
    if ((class197.enabled == 1u)) {
        // F1290..1315 recompute the second original add, not 2*first_add.
        uint half900 = s.words.w & 65535u;
        precise float alpha901 = qcm_ps582_e_half2(half900).x;
        precise float4 record903 = asfloat(p.material72);
        precise float amount906 = record903.w * alpha901;
        precise float add913 = amount906 * record903.x;
        precise float add914 = amount906 * record903.y;
        precise float add915 = amount906 * record903.z;
        precise float sum916 = add913 + e.x;
        precise float sum917 = add914 + e.y;
        precise float sum918 = add915 + e.z;
        if ((!qcm_ps582_e_finite(amount906) || !qcm_ps582_e_finite3(float3(add913, add914, add915))
            || !qcm_ps582_e_finite3(float3(sum916, sum917, sum918)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        e = float3(sum916, sum917, sum918);
    }
    r.rgb = e; // Exactly the finite preview coefficient %920..922.
    r.computed = 1u;
    return r;
}

qcm_ps582_e_RgbResult qcm_ps582_e_local(qcm_ps582_e_Profile p, qcm_ps582_e_RgbResult coefficient,
    qcm_ps582_e_BoolResult class600, qcm_ps582_e_Vec3 sampled_rgb) {
    qcm_ps582_e_RgbResult r = (qcm_ps582_e_RgbResult)0;
    r.issues = p.issues | coefficient.issues | class600.issues | qcm_ps582_e_gate(sampled_rgb.gate);
    if ((p.computed != 1u || coefficient.computed != 1u || class600.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(coefficient.rgb) || !qcm_ps582_e_finite3(sampled_rgb.value))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    // F2522..2543: resource73/+308 remapped t0space3, s9, final %1385/%1386 UV.
    precise float red1937 = sampled_rgb.value.x * coefficient.rgb.x;
    precise float green1938 = sampled_rgb.value.y * coefficient.rgb.y;
    precise float blue1939 = sampled_rgb.value.z * coefficient.rgb.z;
    if ((!qcm_ps582_e_finite3(float3(red1937, green1938, blue1939)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // Exact FLAGS bit20 clear: preserve the above values; no scene4.x substituted.
    uint half1591 = (p.packed180 >> 22u) << 5u;
    r.issues = qcm_ps582_e_half_issues(half1591);
    if ((r.issues != 0u)) { return r; }
    precise float gain1592 = qcm_ps582_e_half2(half1591).x;
    // F2544..2557: the multiply AND Dot3 execute before final ordinary/class selection.
    precise float scaled1950 = red1937 * gain1592;
    if ((!qcm_ps582_e_finite(scaled1950))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float red1951 = select(class600.enabled == 1u, scaled1950, red1937);
    precise float3 weights = float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
    precise float luminance1952 = dot(float3(red1951, green1938, blue1939), weights);
    if ((!qcm_ps582_e_finite(luminance1952))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.rgb = float3(select(class600.enabled == 1u, 0.0, red1937), select(class600.enabled == 1u, luminance1952, green1938), select(class600.enabled == 1u, 0.0, blue1939));
    r.computed = 1u;
    return r;
}

qcm_ps582_e_RgbResult qcm_ps582_e_loop_single(qcm_ps582_e_Profile p, qcm_ps582_e_RgbResult local_e,
    qcm_ps582_e_Word runtime_count) {
    qcm_ps582_e_RgbResult r = (qcm_ps582_e_RgbResult)0;
    r.issues = p.issues | local_e.issues | qcm_ps582_e_gate(runtime_count.gate);
    if ((p.computed != 1u || local_e.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // F1066, F2745, F3036..3038, F3058..3073: first body E is selected directly.
    // The native branch gate makes %710=false/%1161=false; this is the first layer.
    // Runtime count is still a qualified endpoint distinct from file layer count.
    if ((runtime_count.value != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((!qcm_ps582_e_finite3(local_e.rgb))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.rgb = local_e.rgb; // Original %2414..2416; no alpha/height weight multiply on first layer.
    r.computed = 1u;
    return r;
}

qcm_ps582_e_PairResult qcm_ps582_e_overlay(qcm_ps582_e_Profile p, qcm_ps582_e_Screen screen,
    qcm_ps582_e_RgbResult loop_e, qcm_ps582_e_Vec3 postloop_rgb,
    qcm_ps582_e_Word scene20_x, qcm_ps582_e_Vec4 prelude_572_575) {
    qcm_ps582_e_PairResult r = (qcm_ps582_e_PairResult)0;
    r.issues = p.issues | screen.issues | loop_e.issues | qcm_ps582_e_gate(postloop_rgb.gate);
    if ((p.computed != 1u || screen.computed != 1u || loop_e.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(loop_e.rgb) || !qcm_ps582_e_finite3(postloop_rgb.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.rgb = postloop_rgb.value;
    r.emission = loop_e.rgb;
    if ((screen.prelude_required == 1u)) {
        // F3306..3347. The preceding selected-instance/frame prelude is NOT implemented here.
        // Its effective %572..575 requires qualification even when the E bit32 is clear.
        r.issues = qcm_ps582_e_gate(scene20_x.gate) | qcm_ps582_e_gate(prelude_572_575.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite4(prelude_572_575.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        if (((scene20_x.value & 16u) != 0u)) {
            precise float3 delta = prelude_572_575.value.xyz - postloop_rgb.value;
            precise float3 weighted = delta * prelude_572_575.value.w;
            precise float3 mixed_rgb = weighted + postloop_rgb.value;
            if ((!qcm_ps582_e_finite3(delta) || !qcm_ps582_e_finite3(weighted) || !qcm_ps582_e_finite3(mixed_rgb))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
            r.rgb = mixed_rgb;
        }
        if (((scene20_x.value & 32u) != 0u)) {
            precise float3 delta = prelude_572_575.value.xyz - loop_e.rgb;
            precise float3 weighted = delta * prelude_572_575.value.w;
            precise float3 mixed_e = weighted + loop_e.rgb;
            if ((!qcm_ps582_e_finite3(delta) || !qcm_ps582_e_finite3(weighted) || !qcm_ps582_e_finite3(mixed_e))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
            r.emission = mixed_e;
        }
    }
    r.computed = 1u;
    return r;
}

qcm_ps582_e_PairResult qcm_ps582_e_instance_finish(qcm_ps582_e_Profile p, qcm_ps582_e_Selected s,
    qcm_ps582_e_BoolResult class197, qcm_ps582_e_PairResult overlay) {
    qcm_ps582_e_PairResult r = (qcm_ps582_e_PairResult)0;
    r.issues = p.issues | class197.issues | overlay.issues | qcm_ps582_e_gate(s.gate);
    if ((p.computed != 1u || class197.computed != 1u || overlay.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(overlay.rgb) || !qcm_ps582_e_finite3(overlay.emission))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    // F3357..3380: all seven original half decodes precede %197 and w==0 branch.
    uint3 h_rgb = uint3(s.words.x & 65535u, s.words.x >> 16u, s.words.y & 65535u);
    uint3 h_e = qcm_ps582_e_packed_halfwords(s.words.z);
    uint h_a = s.words.w & 65535u;
    r.issues = qcm_ps582_e_half_issues(h_rgb.x) | qcm_ps582_e_half_issues(h_rgb.y) | qcm_ps582_e_half_issues(h_rgb.z)
        | qcm_ps582_e_half_issues(h_e.x) | qcm_ps582_e_half_issues(h_e.y) | qcm_ps582_e_half_issues(h_e.z) | qcm_ps582_e_half_issues(h_a);
    if ((r.issues != 0u)) { return r; }
    precise float rgb_r = qcm_ps582_e_half2(h_rgb.x).x;
    precise float rgb_g = qcm_ps582_e_half2(h_rgb.y).x;
    precise float rgb_b = qcm_ps582_e_half2(h_rgb.z).x;
    precise float e_r = qcm_ps582_e_half2(h_e.x).x;
    precise float e_g = qcm_ps582_e_half2(h_e.y).x;
    precise float e_b = qcm_ps582_e_half2(h_e.z).x;
    precise float e_alpha = qcm_ps582_e_half2(h_a).x;
    precise float out_r = rgb_r * overlay.rgb.x;
    precise float out_g = rgb_g * overlay.rgb.y;
    precise float out_b = rgb_b * overlay.rgb.z;
    r.rgb = float3(out_r, out_g, out_b);
    if ((!qcm_ps582_e_finite3(r.rgb))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.emission = overlay.emission;
    if ((class197.enabled == 1u)) {
        precise float record2650 = asfloat(p.material72.w);
        if ((!qcm_ps582_e_finite(record2650))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        if ((record2650 == 0.0)) { // F3388: UNE; finite +0 and -0 both take this multiply branch.
            precise float first_r = e_r * overlay.emission.x;
            precise float second_r = first_r * e_alpha;
            precise float first_g = e_g * overlay.emission.y;
            precise float second_g = first_g * e_alpha;
            precise float first_b = e_b * overlay.emission.z;
            precise float second_b = first_b * e_alpha;
            if ((!qcm_ps582_e_finite3(float3(first_r, first_g, first_b)) || !qcm_ps582_e_finite3(float3(second_r, second_g, second_b)))) {
                r.issues = qcm_ps582_e_NONFINITE; return r;
            }
            r.emission = float3(second_r, second_g, second_b);
        }
    }
    r.computed = 1u; // E ends at %2660..2662. Wet/decal, radiance, aux and terminal remain external.
    return r;
}
