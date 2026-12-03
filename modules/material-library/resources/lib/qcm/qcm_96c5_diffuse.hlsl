// requires: qcm_cached_numeric
// Private own96c5 Target1 D source candidate; no bindings or entry point.
// Native PS96c576 record contract; coefficients come from the selected instance.
// Dependency: unchanged qcm_cached_numeric.wgsl, fixed5 word leaf only.
// Source-ordered preview arithmetic is not original GPU word equivalence.
// Profile2 opts into three OWN mapped fixed5 leaves. Frame/material affines
// remain source-ordered signed32-domain operations, including zero weights.

static const uint qcm_96c5_ISSUE_MISSING = 1u;
static const uint qcm_96c5_ISSUE_QUALIFICATION = 2u;
static const uint qcm_96c5_ISSUE_NONFINITE = 4u;
static const uint qcm_96c5_ISSUE_DOMAIN = 8u;
static const uint qcm_96c5_ISSUE_PROFILE = 16u;
static const uint qcm_96c5_ISSUE_PRODUCER = 32u;
static const uint qcm_96c5_ISSUE_UNSUPPORTED = 64u;

struct qcm_96c5_Gate { uint provided; uint qualified; };
qcm_96c5_Gate qcm_96c5_Gate_make(uint provided, uint qualified) { qcm_96c5_Gate result_struct = {provided, qualified}; return result_struct; }struct qcm_96c5_Scalar { float value; qcm_96c5_Gate gate; };
qcm_96c5_Scalar qcm_96c5_Scalar_make(float value, qcm_96c5_Gate gate) { qcm_96c5_Scalar result_struct = {value, gate}; return result_struct; }struct qcm_96c5_Vector { float3 value; qcm_96c5_Gate gate; };
qcm_96c5_Vector qcm_96c5_Vector_make(float3 value, qcm_96c5_Gate gate) { qcm_96c5_Vector result_struct = {value, gate}; return result_struct; }struct qcm_96c5_Row { float4 value; qcm_96c5_Gate gate; };
qcm_96c5_Row qcm_96c5_Row_make(float4 value, qcm_96c5_Gate gate) { qcm_96c5_Row result_struct = {value, gate}; return result_struct; }struct qcm_96c5_Integer { uint value; qcm_96c5_Gate gate; };
qcm_96c5_Integer qcm_96c5_Integer_make(uint value, qcm_96c5_Gate gate) { qcm_96c5_Integer result_struct = {value, gate}; return result_struct; }struct qcm_96c5_ScalarResult { float value; uint computed; uint issues; };
qcm_96c5_ScalarResult qcm_96c5_ScalarResult_make(float value, uint computed, uint issues) { qcm_96c5_ScalarResult result_struct = {value, computed, issues}; return result_struct; }struct qcm_96c5_VectorResult { float3 value; uint computed; uint issues; };
qcm_96c5_VectorResult qcm_96c5_VectorResult_make(float3 value, uint computed, uint issues) { qcm_96c5_VectorResult result_struct = {value, computed, issues}; return result_struct; }uint qcm_96c5_gate(qcm_96c5_Gate g) {
    if ((g.provided != 1u)) { return qcm_96c5_ISSUE_MISSING; }
    if ((g.qualified != 1u)) { return qcm_96c5_ISSUE_QUALIFICATION; }
    return 0u;
}
bool qcm_96c5_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_96c5_finite3(float3 x) {
    return all((asuint(x) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}
bool qcm_96c5_finite4(float4 x) {
    return all((asuint(x) & ((uint4)(0x7f800000u))) != ((uint4)(0x7f800000u)));
}
uint qcm_96c5_scalar(qcm_96c5_Scalar p) {
    return qcm_96c5_gate(p.gate) | select(qcm_96c5_finite(p.value), 0u, qcm_96c5_ISSUE_NONFINITE);
}
uint qcm_96c5_vector(qcm_96c5_Vector p) {
    return qcm_96c5_gate(p.gate) | select(qcm_96c5_finite3(p.value), 0u, qcm_96c5_ISSUE_NONFINITE);
}
uint qcm_96c5_row(qcm_96c5_Row p) {
    return qcm_96c5_gate(p.gate) | select(qcm_96c5_finite4(p.value), 0u, qcm_96c5_ISSUE_NONFINITE);
}
qcm_96c5_ScalarResult qcm_96c5_fail_scalar(uint i) { return qcm_96c5_ScalarResult_make(0.0, 0u, i); }
qcm_96c5_VectorResult qcm_96c5_fail_vector(uint i) { return qcm_96c5_VectorResult_make(((float3)(0.0)), 0u, i); }
float qcm_96c5_sat(float x) { return min(max(x, 0.0), 1.0); }
float3 qcm_96c5_sat3(float3 x) { return min(max(x, ((float3)(0.0))), ((float3)(1.0))); }
// Dot3 source operation; WGSL backend fusion/rounding is not promised.
float qcm_96c5_dot(float3 a, float3 b) { return dot(a, b); }
qcm_96c5_VectorResult qcm_96c5_normalize(float3 x) {
    precise float d = qcm_96c5_dot(x, x);
    if ((!qcm_96c5_finite3(x) || !qcm_96c5_finite(d))) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_NONFINITE); }
    if ((!(d > 0.0))) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_DOMAIN); }
    precise float r = rsqrt(d);
    precise float3 v = x * r;
    if ((!qcm_96c5_finite(r) || !qcm_96c5_finite3(v))) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_VectorResult_make(v, 1u, 0u);
}

// F2392..2418: original word seed + one correction, not builtin sqrt.
// Only nonnegative finite sampled color; signed nsw recipe then F32 math.
qcm_96c5_ScalarResult qcm_96c5_color_root(float x) {
    if ((!qcm_96c5_finite(x))) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE); }
    // Reject negative-zero as well: the original signed nsw seed subtraction
    // would overflow for its sign word. Actual UNORM sampled zero is +0.
    if (((asuint(x)&0x80000000u)!=0u)) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_DOMAIN); }
    int half_word = asint(x) >> 1u;
    int seed_word = 1597463174 - half_word;
    precise float seed = asfloat(seed_word);
    precise float a = seed * x;
    precise float b = seed * 0.5;
    precise float c = b * a;
    precise float d = 1.5 - c;
    precise float v = d * a;
    if ((!qcm_96c5_finite(v))) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_ScalarResult_make(v, 1u, 0u);
}

struct qcm_96c5_Raw {
    uint4 r8; uint4 r85; uint4 r86; uint4 r87;
    uint4 r88; uint4 r89; uint4 r90; uint4 r91;
    uint4 r92; uint4 r93; qcm_96c5_Gate gate;
};
qcm_96c5_Raw qcm_96c5_Raw_make(uint4 r8, uint4 r85, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r92, uint4 r93, qcm_96c5_Gate gate) { qcm_96c5_Raw result_struct = {r8, r85, r86, r87, r88, r89, r90, r91, r92, r93, gate}; return result_struct; }// File-derived record coefficients are consumed below. Reject only branches
// that this Target1 implementation does not transcribe or bind.
uint qcm_96c5_raw(qcm_96c5_Raw p) {
    uint i = qcm_96c5_gate(p.gate);
    if ((i != 0u)) { return i; }
    uint flags = p.r85.x;
    uint exec = p.r85.y;
    bool supported = (flags & 0x01010180u) == 0x01010180u &&
        (flags & 0xf026ba00u) == 0u && (exec & 0x00002000u) != 0u &&
        (exec & 0x47520340u) == 0u && (p.r8.y & 0x00401000u) == 0u &&
        (p.r86.x >> 16u) == 0x0101u;
    return select(supported, 0u, qcm_96c5_ISSUE_UNSUPPORTED);
}
float3 qcm_96c5_byte3(uint w) {
    return float3(float(w & 255u), float((w >> 8u) & 255u), float((w >> 16u) & 255u));
}
struct qcm_96c5_Scope {
    qcm_96c5_Gate identity;
    qcm_96c5_Integer layer_count;
    // Authored source branch qualifications, not recovered runtime flags.
    qcm_96c5_Gate first_layer_executed;
    qcm_96c5_Gate instance_kind6_inactive;
    qcm_96c5_Gate instance_override_inactive;
    qcm_96c5_Gate postloop_overlay_inactive;
    qcm_96c5_Gate weather_surface_inactive;
    qcm_96c5_Gate coating_inactive;
    qcm_96c5_Gate ordinary;
    qcm_96c5_Integer scene24;
};
qcm_96c5_Scope qcm_96c5_Scope_make(qcm_96c5_Gate identity, qcm_96c5_Integer layer_count, qcm_96c5_Gate first_layer_executed, qcm_96c5_Gate instance_kind6_inactive, qcm_96c5_Gate instance_override_inactive, qcm_96c5_Gate postloop_overlay_inactive, qcm_96c5_Gate weather_surface_inactive, qcm_96c5_Gate coating_inactive, qcm_96c5_Gate ordinary, qcm_96c5_Integer scene24) { qcm_96c5_Scope result_struct = {identity, layer_count, first_layer_executed, instance_kind6_inactive, instance_override_inactive, postloop_overlay_inactive, weather_surface_inactive, coating_inactive, ordinary, scene24}; return result_struct; }uint qcm_96c5_scope(qcm_96c5_Scope p) {
    uint i = qcm_96c5_gate(p.identity) | qcm_96c5_gate(p.layer_count.gate) |
        qcm_96c5_gate(p.first_layer_executed) | qcm_96c5_gate(p.instance_kind6_inactive) |
        qcm_96c5_gate(p.instance_override_inactive) | qcm_96c5_gate(p.postloop_overlay_inactive) |
        qcm_96c5_gate(p.weather_surface_inactive) | qcm_96c5_gate(p.coating_inactive) |
        qcm_96c5_gate(p.ordinary) | qcm_96c5_gate(p.scene24.gate);
    if ((i != 0u)) { return i; }
    // scene24 low two bits select special mode; bit4 alters Cd separately.
    if ((p.layer_count.value != 1u || (p.scene24.value & 19u) != 0u)) {
        return qcm_96c5_ISSUE_UNSUPPORTED;
    }
    return 0u;
}
struct qcm_96c5_SurfaceInputs {
    qcm_96c5_Raw raw; qcm_96c5_Scope scope;
    qcm_96c5_Row t71; qcm_96c5_Row t72; qcm_96c5_Row t78;
    // Original PS instance-word phi %190/%191 (t24/t12), not a VS varying.
    uint2 instance_tint_words; qcm_96c5_Gate instance_tint_gate;
    qcm_96c5_Vector geometric_normal; qcm_96c5_Vector tangent; qcm_96c5_Vector bitangent;
    qcm_96c5_Scalar front_face_sign;
    // Same interpolated original basis/sample/UV and actual view/SamplerState.
    qcm_96c5_Gate sample_contract;
};
qcm_96c5_SurfaceInputs qcm_96c5_SurfaceInputs_make(qcm_96c5_Raw raw, qcm_96c5_Scope scope, qcm_96c5_Row t71, qcm_96c5_Row t72, qcm_96c5_Row t78, uint2 instance_tint_words, qcm_96c5_Gate instance_tint_gate, qcm_96c5_Vector geometric_normal, qcm_96c5_Vector tangent, qcm_96c5_Vector bitangent, qcm_96c5_Scalar front_face_sign, qcm_96c5_Gate sample_contract) { qcm_96c5_SurfaceInputs result_struct = {raw, scope, t71, t72, t78, instance_tint_words, instance_tint_gate, geometric_normal, tangent, bitangent, front_face_sign, sample_contract}; return result_struct; }struct qcm_96c5_Surface {
    float3 cd; float3 f0; float3 normal; float3 extra_rgb;
    float g08; float g146; float occlusion; float coverage;
    float material_h; float material_weight; float coat; float micro_override;
    float highlight_weight; float local_luminance; float mark;
    uint computed; uint issues;
};
qcm_96c5_Surface qcm_96c5_Surface_make(float3 cd, float3 f0, float3 normal, float3 extra_rgb, float g08, float g146, float occlusion, float coverage, float material_h, float material_weight, float coat, float micro_override, float highlight_weight, float local_luminance, float mark, uint computed, uint issues) { qcm_96c5_Surface result_struct = {cd, f0, normal, extra_rgb, g08, g146, occlusion, coverage, material_h, material_weight, coat, micro_override, highlight_weight, local_luminance, mark, computed, issues}; return result_struct; }qcm_96c5_Surface qcm_96c5_fail_surface(uint i) {
    return qcm_96c5_Surface_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0u,i);
}
qcm_96c5_Surface qcm_96c5_surface(qcm_96c5_SurfaceInputs p) {
    uint i = qcm_96c5_raw(p.raw) | qcm_96c5_scope(p.scope) | qcm_96c5_row(p.t71) |
        qcm_96c5_row(p.t72) | qcm_96c5_row(p.t78) | qcm_96c5_gate(p.instance_tint_gate) |
        qcm_96c5_vector(p.geometric_normal) | qcm_96c5_vector(p.tangent) |
        qcm_96c5_vector(p.bitangent) | qcm_96c5_scalar(p.front_face_sign) | qcm_96c5_gate(p.sample_contract);
    if ((i != 0u)) { return qcm_96c5_fail_surface(i); }
    if ((any(p.t71.value < ((float4)(0.0))) || any(p.t71.value > ((float4)(1.0))) ||
        any(p.t72.value < ((float4)(0.0))) || any(p.t72.value > ((float4)(1.0))) ||
        any(p.t78.value < ((float4)(0.0))) || any(p.t78.value > ((float4)(1.0))) ||
        (p.front_face_sign.value != 1.0 && p.front_face_sign.value != -1.0))) {
        return qcm_96c5_fail_surface(qcm_96c5_ISSUE_DOMAIN);
    }
    // Own bit29-clear color path F2381..2449; bit12-clear tint mask phi=1.
    qcm_96c5_ScalarResult roots_r = qcm_96c5_color_root(p.t71.value.x);
    qcm_96c5_ScalarResult roots_g = qcm_96c5_color_root(p.t71.value.y);
    qcm_96c5_ScalarResult roots_b = qcm_96c5_color_root(p.t71.value.z);
    uint ri = roots_r.issues | roots_g.issues | roots_b.issues;
    if ((ri != 0u)) { return qcm_96c5_fail_surface(ri | qcm_96c5_ISSUE_PRODUCER); }
    precise float inv255_hi = asfloat(0x3b808081u);
    precise float inv255_lo = asfloat(0x3b808080u);
    precise float3 color_min = qcm_96c5_byte3(p.raw.r88.y) * inv255_hi;
    precise float3 color_max = qcm_96c5_byte3(p.raw.r88.x) * inv255_hi;
    precise float2 slopes_xy = float2(f16tof32((p.raw.r88.z) & 65535u), f16tof32((p.raw.r88.z) >> 16u));
    precise float2 slopes_za = float2(f16tof32((p.raw.r88.w) & 65535u), f16tof32((p.raw.r88.w) >> 16u));
    precise float3 c0 = float3(roots_r.value, roots_g.value, roots_b.value) - color_min;
    precise float3 c1 = c0 * float3(slopes_xy, slopes_za.x);
    precise float3 c2 = c1 + color_max;
    precise float3 c3 = qcm_96c5_sat3(c2);
    precise float3 c4 = c3 * c3;
    precise float3 c5 = c4 - p.t71.value.xyz;
    precise float3 c6 = c5 * 1.0;
    precise float3 local_rgb = c6 + p.t71.value.xyz;
    precise float s0 = p.t71.value.w * float(p.raw.r86.x & 255u);
    precise float s1 = s0 + float((p.raw.r86.x >> 8u) & 255u);
    precise float s2 = s1 * inv255_lo;
    precise float s3 = (float(p.raw.r88.x >> 24u) - float(p.raw.r88.y >> 24u)) * inv255_hi;
    precise float s4 = qcm_96c5_sat(s2 + s3);
    precise float split_s = ((s4 - s2) * 1.0) + s2;
    precise float2 tint_rg = float2(f16tof32((p.instance_tint_words.x) & 65535u), f16tof32((p.instance_tint_words.x) >> 16u));
    precise float2 tint_ba = float2(f16tof32((p.instance_tint_words.y) & 65535u), f16tof32((p.instance_tint_words.y) >> 16u));
    precise float3 tint = float3(tint_rg, tint_ba.x);
    precise float3 rgb = tint * local_rgb; // F3378..3380 before Cd/F0 split.
    precise float luma0 = qcm_96c5_dot(local_rgb, float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float luma1 = luma0 * float((p.raw.r86.z >> 8u) & 255u);
    precise float luma2 = luma1 + float(p.raw.r86.z & 255u);
    precise float local_luma = qcm_96c5_sat(luma2 * inv255_hi);
    // F2558..2612 normal/G/occlusion; bit30-clear G remap is inactive.
    precise float g0 = p.t72.value.x * float(p.raw.r86.y & 255u);
    precise float g1 = g0 + float((p.raw.r86.y >> 8u) & 255u);
    precise float local_g = g1 * inv255_lo;
    precise float normal_scale = float((p.raw.r86.y >> 16u) & 255u) * inv255_lo;
    precise float na = (p.t72.value.y - 0.5) * normal_scale + 0.5;
    precise float nb = (p.t72.value.w - 0.5) * normal_scale + 0.5;
    precise float nx0 = na * 2.0 + -1.0;
    precise float ny0 = nb * 2.0 + -1.0;
    precise float nx1 = (nx0 + ny0) * 0.5;
    precise float ny1 = (nx0 - ny0) * 0.5;
    precise float nz1 = (1.0 - abs(nx1)) - abs(ny1);
    precise float nd = qcm_96c5_dot(float3(nx1, ny1, nz1), float3(nx1, ny1, nz1));
    if ((!qcm_96c5_finite(nd) || !(nd > 0.0))) { return qcm_96c5_fail_surface(qcm_96c5_ISSUE_DOMAIN); }
    precise float nr = rsqrt(nd);
    precise float nx = nx1 * nr;
    precise float ny = ny1 * nr;
    // R85 bit21-clear identity rows (F1602..1607), then F3404..3442.
    precise float2 normal_xy = float2(dot(float2(nx, ny),float2(1.0, 0.0)), dot(float2(nx, ny),float2(0.0, 1.0)));
    precise float zz = 1.0 - dot(normal_xy,normal_xy) * asfloat(0x3f19999au);
    qcm_96c5_VectorResult nn = qcm_96c5_normalize(float3(normal_xy, zz));
    if ((nn.computed != 1u)) { return qcm_96c5_fail_surface(nn.issues | qcm_96c5_ISSUE_PRODUCER); }
    // R8.y bit12-clear: original two-sided sign test inactive, literal+1.
    precise float3 a = nn.value.z * p.geometric_normal.value;
    precise float3 b = nn.value.x * p.tangent.value;
    precise float3 c = b + a;
    precise float3 d = nn.value.y * p.bitangent.value;
    qcm_96c5_VectorResult world_n = qcm_96c5_normalize(c + d);
    if ((world_n.computed != 1u)) { return qcm_96c5_fail_surface(world_n.issues | qcm_96c5_ISSUE_PRODUCER); }
    precise float k = qcm_96c5_sat(split_s + asfloat(0xbdcccccdu)) * asfloat(0x3f8e38e4u);
    precise float3 cd = qcm_96c5_sat3(qcm_96c5_sat(1.0-k) * rgb);
    precise float3 f0 = qcm_96c5_sat3(k * rgb + ((float3)(min(split_s,asfloat(0x3dcccccdu)))));
    precise float gs = qcm_96c5_sat(local_g);
    // Flags16/24: t78 RGB-selection is (B,G,R); byte13 source coefficient.
    precise float ex_scale = float((p.raw.r86.z >> 16u) & 255u) * asfloat(0x3c008081u);
    precise float3 ex0 = p.t78.value.zyx * ex_scale;
    precise float cdmax = max(cd.x,max(cd.y,cd.z));
    precise float recip = 0.0;
    if ((cdmax > 0.0)) { recip = asfloat(2129859010 - asint(cdmax)); }
    precise float3 ex1 = cd * ex0;
    precise float3 extra_rgb = ex1 * recip; // original Cd*extra, THEN word reciprocal.
    if ((!qcm_96c5_finite3(rgb) || !qcm_96c5_finite(split_s) || !qcm_96c5_finite3(cd) ||
        !qcm_96c5_finite3(f0) || !qcm_96c5_finite3(extra_rgb) || !qcm_96c5_finite(local_luma) ||
        !qcm_96c5_finite3(tint))) {
        return qcm_96c5_fail_surface(qcm_96c5_ISSUE_NONFINITE);
    }
    // Raw flags17/15/18 clear give h/weight/coat/highlight0. EXEC17 clear
    // gives micro-override0. Mark EXEC22 clear + initialized0; layer coverage1.
    return qcm_96c5_Surface_make(cd,f0,world_n.value,extra_rgb,gs*asfloat(0x3f4ccccdu),
        qcm_96c5_sat(gs*asfloat(0x3fbae148u)),p.t72.value.z,1.0,0.0,0.0,0.0,0.0,0.0,local_luma,0.0,1u,0u);
}

struct qcm_96c5_FilterInputs {
    qcm_96c5_Vector geometric_normal;
    qcm_96c5_Vector coarse_dx_ng; qcm_96c5_Vector coarse_dy_ng;
    qcm_96c5_Scalar camera9_z; qcm_96c5_Gate same_quad;
};
qcm_96c5_FilterInputs qcm_96c5_FilterInputs_make(qcm_96c5_Vector geometric_normal, qcm_96c5_Vector coarse_dx_ng, qcm_96c5_Vector coarse_dy_ng, qcm_96c5_Scalar camera9_z, qcm_96c5_Gate same_quad) { qcm_96c5_FilterInputs result_struct = {geometric_normal, coarse_dx_ng, coarse_dy_ng, camera9_z, same_quad}; return result_struct; }struct qcm_96c5_Filtered {
    float3 geometric_normal; float roughness; float g; uint computed; uint issues;
};
qcm_96c5_Filtered qcm_96c5_Filtered_make(float3 geometric_normal, float roughness, float g, uint computed, uint issues) { qcm_96c5_Filtered result_struct = {geometric_normal, roughness, g, computed, issues}; return result_struct; }qcm_96c5_Filtered qcm_96c5_filtered(qcm_96c5_Surface s, qcm_96c5_FilterInputs p) {
    uint i = s.issues | qcm_96c5_vector(p.geometric_normal) | qcm_96c5_vector(p.coarse_dx_ng) |
        qcm_96c5_vector(p.coarse_dy_ng) | qcm_96c5_scalar(p.camera9_z) | qcm_96c5_gate(p.same_quad);
    if ((s.computed != 1u || i != 0u)) { return qcm_96c5_Filtered_make(((float3)(0.0)),0.0,0.0,0u,i|qcm_96c5_ISSUE_PRODUCER); }
    qcm_96c5_VectorResult n = qcm_96c5_normalize(p.geometric_normal.value);
    if ((n.computed != 1u)) { return qcm_96c5_Filtered_make(((float3)(0.0)),0.0,0.0,0u,n.issues); }
    precise float base = max(1.0-s.g08,asfloat(0x3cf5c28fu));
    precise float b2 = base*base;
    precise float mult = p.camera9_z.value*asfloat(0x3eb504f3u);
    precise float3 dd = abs(p.coarse_dy_ng.value)+abs(p.coarse_dx_ng.value);
    precise float3 perturbed = dd*mult+n.value;
    qcm_96c5_VectorResult pnorm = qcm_96c5_normalize(perturbed);
    if ((pnorm.computed != 1u)) { return qcm_96c5_Filtered_make(n.value,0.0,0.0,0u,pnorm.issues); }
    precise float cos_delta = qcm_96c5_dot(pnorm.value,n.value)+ -1.0;
    precise float correction = cos_delta*asfloat(0x3c5e5bd8u);
    precise float radicand = max(b2*b2-correction,0.0);
    // Original Log/Exp path, not arbitrary epsilon or replacement sqrt.
    if ((!qcm_96c5_finite(radicand) || !(radicand > 0.0))) {
        return qcm_96c5_Filtered_make(n.value,0.0,0.0,0u,qcm_96c5_ISSUE_DOMAIN);
    }
    precise float lg = log2(radicand);
    precise float ex = exp2(lg*0.25);
    precise float g = 1.0-ex;
    if ((!qcm_96c5_finite(lg) || !qcm_96c5_finite(ex) || !qcm_96c5_finite(g))) {
        return qcm_96c5_Filtered_make(n.value,0.0,0.0,0u,qcm_96c5_ISSUE_NONFINITE);
    }
    return qcm_96c5_Filtered_make(n.value,ex,g,1u,0u);
}

// Source affine profile: original multiply then add, representable fptosi.
// Name describes the conversion domain, not native floating equivalence.
qcm_96c5_ScalarResult qcm_96c5_source_affine(float x, float coef, float bias) {
    if ((!qcm_96c5_finite(x) || !qcm_96c5_finite(coef) || !qcm_96c5_finite(bias))) {
        return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE);
    }
    precise float q = float(asint(x));
    precise float product = q*coef;
    precise float p = bias+product;
    if ((!qcm_96c5_finite(q) || !qcm_96c5_finite(product) || !qcm_96c5_finite(p))) {
        return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE);
    }
    if ((p < -2147483648.0 || p >= 2147483648.0)) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_DOMAIN); }
    precise float v = asfloat(int(p));
    // Bounded finite preview refuses post-conversion NaN/Inf; that wider
    // SAT boundary is not ported by this source-domain branch.
    if ((!qcm_96c5_finite(v))) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_ScalarResult_make(qcm_96c5_sat(v),1u,0u);
}
struct qcm_96c5_Numeric {
    qcm_96c5_Integer profile;
    qcm_96c5_Gate own_main_nl_cache;
    qcm_96c5_Gate own_main_nv_cache;
    qcm_96c5_Gate own_ambient_cache;
};
qcm_96c5_Numeric qcm_96c5_Numeric_make(qcm_96c5_Integer profile, qcm_96c5_Gate own_main_nl_cache, qcm_96c5_Gate own_main_nv_cache, qcm_96c5_Gate own_ambient_cache) { qcm_96c5_Numeric result_struct = {profile, own_main_nl_cache, own_main_nv_cache, own_ambient_cache}; return result_struct; }qcm_96c5_ScalarResult qcm_96c5_fixed5(float x, qcm_96c5_Integer profile, qcm_96c5_Gate own_leaf) {
    uint i = qcm_96c5_gate(profile.gate);
    if ((i != 0u)) { return qcm_96c5_fail_scalar(i); }
    if ((!qcm_96c5_finite(x))) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE); }
    if ((profile.value == 1u)) { return qcm_96c5_source_affine(x,5.0,asfloat(0xcf7dfc4au)); }
    if ((profile.value != 2u)) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_PROFILE); }
    uint ci = qcm_96c5_gate(own_leaf);
    if ((ci != 0u)) { return qcm_96c5_fail_scalar(ci); }
    precise float v = asfloat(qcm_cached_power5_word(asuint(x)));
    if ((!qcm_96c5_finite(v))) { return qcm_96c5_fail_scalar(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_ScalarResult_make(v,1u,0u);
}
// Only these three wrappers license fixed5 profile2 and construct own roots.
qcm_96c5_ScalarResult qcm_96c5_ambient_power(float sat_nv, qcm_96c5_Numeric p) {
    return qcm_96c5_fixed5(1.0-sat_nv,p.profile,p.own_ambient_cache);
}
qcm_96c5_ScalarResult qcm_96c5_main_nl_power(float raw_nl, qcm_96c5_Numeric p) {
    return qcm_96c5_fixed5(1.0-raw_nl,p.profile,p.own_main_nl_cache);
}
qcm_96c5_ScalarResult qcm_96c5_main_nv_power(float raw_nv, qcm_96c5_Numeric p) {
    return qcm_96c5_fixed5(asfloat(0x3f7fff58u)-abs(raw_nv),p.profile,p.own_main_nv_cache);
}
qcm_96c5_ScalarResult qcm_96c5_material_power(float x, float h) {
    precise float coef = 5.0-(h*4.0);
    precise float bias = (h*asfloat(0x4f7dfc4au))+asfloat(0xcf7dfc4au);
    return qcm_96c5_source_affine(x,coef,bias);
}
struct qcm_96c5_View { float3 view; float3 incident_view; float raw_nv; float sat_nv; uint computed; uint issues; };
qcm_96c5_View qcm_96c5_View_make(float3 view, float3 incident_view, float raw_nv, float sat_nv, uint computed, uint issues) { qcm_96c5_View result_struct = {view, incident_view, raw_nv, sat_nv, computed, issues}; return result_struct; }// F1015..22 input %274/276/278, and F7593..94 own material normal.
qcm_96c5_View qcm_96c5_view(qcm_96c5_Surface s, qcm_96c5_Vector camera_relative_position) {
    uint i = s.issues|qcm_96c5_vector(camera_relative_position);
    if ((s.computed != 1u || i != 0u)) { return qcm_96c5_View_make(((float3)(0.0)),((float3)(0.0)),0.0,0.0,0u,i|qcm_96c5_ISSUE_PRODUCER); }
    qcm_96c5_VectorResult iv = qcm_96c5_normalize(camera_relative_position.value);
    if ((iv.computed != 1u)) { return qcm_96c5_View_make(((float3)(0.0)),((float3)(0.0)),0.0,0.0,0u,iv.issues); }
    precise float3 v = ((float3)(-0.0))-iv.value;
    precise float raw = qcm_96c5_dot(s.normal,v);
    if ((!qcm_96c5_finite(raw))) { return qcm_96c5_View_make(v,iv.value,0.0,0.0,0u,qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_View_make(v,iv.value,raw,qcm_96c5_sat(raw),1u,0u);
}

// A genuine original IRRADZ/front semantic cut, BEFORE shared exposure.
// It is not incomingD/ambient output. Native interpolator/SH/selfvis producer
// is caller-owned and explicitly qualified/authored; no defaults supplied.
struct qcm_96c5_FrontInputs {
    qcm_96c5_Vector front_before_exposure_6644;
    qcm_96c5_Vector irradiance_before_exposure_6647;
    qcm_96c5_Scalar scene30_x; qcm_96c5_Integer scene30_w_word;
    qcm_96c5_Integer mapped724_word; qcm_96c5_Scalar mapped724_w;
    qcm_96c5_Scalar source6118; qcm_96c5_Gate original_front_cut;
};
qcm_96c5_FrontInputs qcm_96c5_FrontInputs_make(qcm_96c5_Vector front_before_exposure_6644, qcm_96c5_Vector irradiance_before_exposure_6647, qcm_96c5_Scalar scene30_x, qcm_96c5_Integer scene30_w_word, qcm_96c5_Integer mapped724_word, qcm_96c5_Scalar mapped724_w, qcm_96c5_Scalar source6118, qcm_96c5_Gate original_front_cut) { qcm_96c5_FrontInputs result_struct = {front_before_exposure_6644, irradiance_before_exposure_6647, scene30_x, scene30_w_word, mapped724_word, mapped724_w, source6118, original_front_cut}; return result_struct; }struct qcm_96c5_Front { float3 incident; float3 irradiance; float scene30_x; uint computed; uint issues; };
qcm_96c5_Front qcm_96c5_Front_make(float3 incident, float3 irradiance, float scene30_x, uint computed, uint issues) { qcm_96c5_Front result_struct = {incident, irradiance, scene30_x, computed, issues}; return result_struct; }qcm_96c5_Front qcm_96c5_front(qcm_96c5_FrontInputs p) {
    uint i = qcm_96c5_vector(p.front_before_exposure_6644)|qcm_96c5_vector(p.irradiance_before_exposure_6647)|
        qcm_96c5_scalar(p.scene30_x)|qcm_96c5_gate(p.scene30_w_word.gate)|qcm_96c5_gate(p.mapped724_word.gate)|
        qcm_96c5_scalar(p.mapped724_w)|qcm_96c5_scalar(p.source6118)|qcm_96c5_gate(p.original_front_cut);
    if ((i != 0u)) { return qcm_96c5_Front_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,i); }
    uint eword = (p.scene30_w_word.value<<23u)+1065353216u;
    precise float exponent_scale = asfloat(eword);
    precise float exposure = exponent_scale*p.scene30_x.value;
    precise float3 incident0 = p.front_before_exposure_6644.value*exposure;
    precise float3 irradiance = p.irradiance_before_exposure_6647.value*exposure;
    precise float3 incident = incident0;
    if ((p.source6118.value != 1.0 && p.mapped724_word.value != 0u)) {
        precise float a = p.source6118.value+ -1.0;
        precise float b = p.mapped724_w.value*a;
        precise float scale = b+1.0;
        incident = scale*incident0;
    }
    if ((!qcm_96c5_finite(exponent_scale) || !qcm_96c5_finite(exposure) || !qcm_96c5_finite3(incident) || !qcm_96c5_finite3(irradiance))) {
        return qcm_96c5_Front_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,qcm_96c5_ISSUE_NONFINITE);
    }
    return qcm_96c5_Front_make(incident,irradiance,p.scene30_x.value,1u,0u);
}

struct qcm_96c5_LutSample { float4 rgba; float2 uv; float lod; qcm_96c5_Gate gate; };
qcm_96c5_LutSample qcm_96c5_LutSample_make(float4 rgba, float2 uv, float lod, qcm_96c5_Gate gate) { qcm_96c5_LutSample result_struct = {rgba, uv, lod, gate}; return result_struct; }struct qcm_96c5_LutRequest { float2 uv; float lod; uint computed; uint issues; };
qcm_96c5_LutRequest qcm_96c5_LutRequest_make(float2 uv, float lod, uint computed, uint issues) { qcm_96c5_LutRequest result_struct = {uv, lod, computed, issues}; return result_struct; }qcm_96c5_LutRequest qcm_96c5_lut_request(float nv, float g) {
    if ((!qcm_96c5_finite(nv) || !qcm_96c5_finite(g))) { return qcm_96c5_LutRequest_make(((float2)(0.0)),0.0,0u,qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_LutRequest_make(float2(nv*0.984375+0.0078125, g*0.984375+0.0078125),0.0,1u,0u);
}
uint qcm_96c5_lut(qcm_96c5_LutSample p, qcm_96c5_LutRequest expected) {
    uint i = qcm_96c5_gate(p.gate)|expected.issues;
    if ((i != 0u || expected.computed != 1u)) { return i|qcm_96c5_ISSUE_PRODUCER; }
    if ((!qcm_96c5_finite4(p.rgba) || !qcm_96c5_finite(p.lod) || !all(p.uv==expected.uv))) { return qcm_96c5_ISSUE_NONFINITE|qcm_96c5_ISSUE_QUALIFICATION; }
    if ((p.lod != 0.0)) { return qcm_96c5_ISSUE_QUALIFICATION; }
    return 0u;
}
struct qcm_96c5_AmbientInputs {
    qcm_96c5_Numeric numeric; qcm_96c5_LutSample lut31;
    // Bounded original probe branch: scene235.y>=1 and computed6798>=1.
    // These are source rows, not forced booleans or absent probe=>0.
    qcm_96c5_Scalar camera5_x;
    qcm_96c5_Scalar scene235_y; float2 scene383_zw; qcm_96c5_Gate scene383_gate;
    qcm_96c5_Row scene384;
    qcm_96c5_Scalar entity8; qcm_96c5_Scalar entity12; qcm_96c5_Scalar entity16;
    qcm_96c5_Row entity32; qcm_96c5_Row entity48;
    qcm_96c5_Row entity_environment; uint2 entity_direction_words; qcm_96c5_Gate entity_environment_gate;
    qcm_96c5_Vector scene196; qcm_96c5_Vector camera_relative_position;
    qcm_96c5_Row scene8; qcm_96c5_Vector scene7;
    qcm_96c5_Scalar coarse_dx_sat_nv; qcm_96c5_Scalar coarse_dy_sat_nv;
    qcm_96c5_Gate same_nv_quad;
};
qcm_96c5_AmbientInputs qcm_96c5_AmbientInputs_make(qcm_96c5_Numeric numeric, qcm_96c5_LutSample lut31, qcm_96c5_Scalar camera5_x, qcm_96c5_Scalar scene235_y, float2 scene383_zw, qcm_96c5_Gate scene383_gate, qcm_96c5_Row scene384, qcm_96c5_Scalar entity8, qcm_96c5_Scalar entity12, qcm_96c5_Scalar entity16, qcm_96c5_Row entity32, qcm_96c5_Row entity48, qcm_96c5_Row entity_environment, uint2 entity_direction_words, qcm_96c5_Gate entity_environment_gate, qcm_96c5_Vector scene196, qcm_96c5_Vector camera_relative_position, qcm_96c5_Row scene8, qcm_96c5_Vector scene7, qcm_96c5_Scalar coarse_dx_sat_nv, qcm_96c5_Scalar coarse_dy_sat_nv, qcm_96c5_Gate same_nv_quad) { qcm_96c5_AmbientInputs result_struct = {numeric, lut31, camera5_x, scene235_y, scene383_zw, scene383_gate, scene384, entity8, entity12, entity16, entity32, entity48, entity_environment, entity_direction_words, entity_environment_gate, scene196, camera_relative_position, scene8, scene7, coarse_dx_sat_nv, coarse_dy_sat_nv, same_nv_quad}; return result_struct; }struct qcm_96c5_Ambient { float3 d; float energy_recip_minus_one; uint computed; uint issues; };
qcm_96c5_Ambient qcm_96c5_Ambient_make(float3 d, float energy_recip_minus_one, uint computed, uint issues) { qcm_96c5_Ambient result_struct = {d, energy_recip_minus_one, computed, issues}; return result_struct; }qcm_96c5_Ambient qcm_96c5_fail_ambient(uint i) { return qcm_96c5_Ambient_make(((float3)(0.0)),0.0,0u,i); }
qcm_96c5_Ambient qcm_96c5_ambient(qcm_96c5_Surface s, qcm_96c5_Filtered f, qcm_96c5_View v, qcm_96c5_Front front, qcm_96c5_AmbientInputs p) {
    uint i = s.issues|f.issues|v.issues|front.issues|qcm_96c5_lut(p.lut31,qcm_96c5_lut_request(v.sat_nv,f.g))|
        qcm_96c5_scalar(p.camera5_x)|qcm_96c5_scalar(p.scene235_y)|qcm_96c5_gate(p.scene383_gate)|qcm_96c5_row(p.scene384)|
        qcm_96c5_scalar(p.entity8)|qcm_96c5_scalar(p.entity12)|qcm_96c5_scalar(p.entity16)|
        qcm_96c5_row(p.entity32)|qcm_96c5_row(p.entity48)|qcm_96c5_row(p.entity_environment)|qcm_96c5_gate(p.entity_environment_gate)|
        qcm_96c5_vector(p.scene196)|qcm_96c5_vector(p.camera_relative_position)|qcm_96c5_row(p.scene8)|qcm_96c5_vector(p.scene7)|
        qcm_96c5_scalar(p.coarse_dx_sat_nv)|qcm_96c5_scalar(p.coarse_dy_sat_nv)|qcm_96c5_gate(p.same_nv_quad);
    if ((s.computed!=1u || f.computed!=1u || v.computed!=1u || front.computed!=1u || i!=0u)) { return qcm_96c5_fail_ambient(i|qcm_96c5_ISSUE_PRODUCER); }
    if ((!all((asuint(p.scene383_zw)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u))))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float3 energy = p.lut31.rgba.z*s.f0+((float3)(p.lut31.rgba.w));
    precise float esum = p.lut31.rgba.z+p.lut31.rgba.w;
    if ((!qcm_96c5_finite(esum) || esum==0.0 || !qcm_96c5_finite3(energy))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_DOMAIN); }
    precise float erecip = 1.0/esum;
    precise float er = erecip+ -1.0;
    precise float emax = max(energy.x,max(energy.y,energy.z));
    precise float eremain = 1.0-emax;
    precise float pg0 = emax*f.g+f.g;
    // %3651 bit6 comes from camera5.x, NOT the material R8.x word:
    // F910..915 %579 -> %627; later ORs do not overwrite bit6.
    precise float probe_c = select(p.camera5_x.value==0.0, p.scene384.value.z, p.scene384.value.x);
    precise float probe_b = select(p.camera5_x.value==0.0, p.scene384.value.w, p.scene384.value.y);
    precise float pg1 = probe_c*f.g+probe_b;
    precise float pg2 = p.scene383_zw.x*pg0+p.scene383_zw.y;
    if ((!qcm_96c5_finite(pg0) || !qcm_96c5_finite(pg1) || !qcm_96c5_finite(pg2))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float probe_mix = qcm_96c5_sat(pg1);
    precise float probe_gain = qcm_96c5_sat(pg2);
    if ((p.scene235_y.value<1.0 || probe_gain<1.0)) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_UNSUPPORTED); }
    // Original no-resource probe phi %9144..46=%6695/%6694/%6692.
    precise float3 probe = front.irradiance;
    uint2 packed = p.entity_direction_words;
    precise float dir0 = float(packed.x&2097151u)/2097151.0;
    precise float dir1 = float(((packed.y<<11u)&2095104u)|(packed.x>>21u))/2097151.0;
    precise float dir2 = float((packed.y>>10u)&2097151u)/2097151.0;
    precise float3 direction = float3(dir0*2.0+ -1.0, dir1*2.0+ -1.0, dir2*2.0+ -1.0);
    precise float3 ep = p.entity_environment.value.w*direction+p.entity_environment.value.xyz;
    precise float3 epos = (ep-p.scene196.value)-p.camera_relative_position.value;
    precise float distance2 = qcm_96c5_dot(epos,epos);
    precise float diameter = p.entity_environment.value.w*2.0;
    if ((!qcm_96c5_finite(distance2) || !qcm_96c5_finite(diameter))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    if ((distance2<0.0 || diameter==0.0)) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_DOMAIN); }
    precise float distance = sqrt(distance2);
    precise float distance_ratio = distance/diameter;
    precise float sphere_argument = 1.0-distance_ratio;
    if ((!qcm_96c5_finite(distance) || !qcm_96c5_finite(distance_ratio) || !qcm_96c5_finite(sphere_argument))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float sphere = qcm_96c5_sat(sphere_argument);
    precise float strength_product = p.scene8.value.x*sphere;
    precise float strength_argument = strength_product+p.scene8.value.y;
    if ((!qcm_96c5_finite(strength_product) || !qcm_96c5_finite(strength_argument))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float strength = qcm_96c5_sat(strength_argument);
    precise float height_product = f.geometric_normal.z*p.scene8.value.z;
    precise float height_argument = height_product+p.scene8.value.w;
    if ((!qcm_96c5_finite(height_product) || !qcm_96c5_finite(height_argument))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float height = qcm_96c5_sat(height_argument);
    precise float common_scale = height*strength;
    precise float scalar1 = common_scale*p.entity8.value;
    precise float scalar2 = common_scale*p.entity16.value;
    precise float lum = qcm_96c5_dot(s.cd,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 chroma = ((float3)(1.0));
    if ((lum>asfloat(0x33ff8cf1u))) { chroma = qcm_96c5_sat3((1.0/lum)*s.cd); }
    precise float3 tint_delta = p.entity32.value.xyz-chroma;
    precise float3 entity_tint = tint_delta*p.entity32.value.w+chroma;
    precise float dx2 = p.coarse_dx_sat_nv.value*p.coarse_dx_sat_nv.value;
    precise float dy2 = p.coarse_dy_sat_nv.value*p.coarse_dy_sat_nv.value;
    precise float quad_norm2 = dy2+dx2;
    if ((!qcm_96c5_finite(quad_norm2) || quad_norm2<0.0)) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    precise float quad_norm = sqrt(quad_norm2);
    precise float t = qcm_96c5_sat(max(quad_norm,p.entity12.value));
    precise float h = (p.scene7.value.z-p.scene7.value.y)*t+p.scene7.value.y;
    precise float coef = 5.0-h*4.0;
    precise float bias = h*asfloat(0x4f7dfc4au)+asfloat(0xcf7dfc4au);
    qcm_96c5_ScalarResult frame = qcm_96c5_source_affine(1.0-v.sat_nv,coef,bias);
    if ((frame.computed!=1u)) { return qcm_96c5_fail_ambient(frame.issues|qcm_96c5_ISSUE_PRODUCER); }
    // Frame scene7.x is independent; this part is not dropped from D.
    precise float3 scene_mix = p.scene7.value.x*(((float3)(1.0))-front.incident)+front.incident;
    precise float inc_scale = scalar1*frame.value;
    precise float3 inc_rgb = (inc_scale*entity_tint)*scene_mix;
    // F10831..10864 own ambient micro. Bit shift/add is source recipe.
    precise float na = v.sat_nv*0.5+0.5;
    int ra_word = (asint(na)>>1u)+532487669;
    precise float root = asfloat(ra_word);
    precise float r2 = f.roughness*f.roughness;
    precise float shape = max(asfloat(0x3f0ccccdu)-f.roughness*asfloat(0x3e4ccccdu),1.25-f.roughness*asfloat(0x3fcccccdu));
    precise float numerator = (min(r2*4.0,1.0)+root)*shape;
    precise float denominator = root+asfloat(0x3ccccccdu);
    if ((!qcm_96c5_finite(denominator) || denominator==0.0)) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_DOMAIN); }
    qcm_96c5_ScalarResult p5 = qcm_96c5_ambient_power(v.sat_nv,p.numeric);
    if ((p5.computed!=1u)) { return qcm_96c5_fail_ambient(p5.issues|qcm_96c5_ISSUE_PRODUCER); }
    precise float a = (numerator/denominator)*na;
    precise float complement = (1.0-p5.value)*asfloat(0x3f866666u);
    precise float mr = (a-complement)*f.roughness;
    precise float base_micro = (complement+r2*asfloat(0x3ec28f5cu))+mr;
    precise float micro = (1.0-base_micro)*s.micro_override+base_micro;
    precise float highlight = 0.0;
    if ((s.highlight_weight>0.0)) {
        precise float hp0 = v.sat_nv*asfloat(0x3f630ea2u)+asfloat(0x3d090258u);
        precise float hp1 = hp0*v.sat_nv+asfloat(0x3c98a28eu);
        highlight = hp1*s.highlight_weight;
    }
    precise float3 env_delta = p.entity48.value.xyz-((float3)(1.0));
    precise float3 env_tint = env_delta*p.entity48.value.w+((float3)(1.0));
    precise float bump = scalar2+1.0;
    precise float3 env0 = bump*env_tint;
    precise float3 env1 = p.scene7.value.x*(((float3)(1.0))-env0)+env0;
    precise float extra_scale = p.scene7.value.x*scalar2;
    precise float3 extra = extra_scale*env_tint;
    // Material h/weight0 do not skip original power or finite/domain checks.
    qcm_96c5_ScalarResult material = qcm_96c5_material_power(1.0-v.sat_nv,s.material_h);
    if ((material.computed!=1u)) { return qcm_96c5_fail_ambient(material.issues|qcm_96c5_ISSUE_PRODUCER); }
    precise float material_mix = material.value*s.material_weight;
    precise float residual = 1.0-material_mix;
    precise float core_scale = residual*eremain;
    precise float3 response = ((float3)(highlight))+micro*env1;
    precise float3 d0 = response*front.incident;
    precise float3 d1 = d0*core_scale;
    precise float3 d2 = d1+extra;
    precise float3 d = d2*s.coverage;
    if ((!qcm_96c5_finite(probe_mix) || !qcm_96c5_finite3(probe) || !qcm_96c5_finite3(inc_rgb) ||
        !qcm_96c5_finite3(entity_tint) || !qcm_96c5_finite(t) || !qcm_96c5_finite(h) ||
        !qcm_96c5_finite(root) || !qcm_96c5_finite(micro) || !qcm_96c5_finite(highlight) ||
        !qcm_96c5_finite(er) || !qcm_96c5_finite3(d))) { return qcm_96c5_fail_ambient(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_Ambient_make(d,er,1u,0u);
}

struct qcm_96c5_MainInputs {
    qcm_96c5_Numeric numeric; qcm_96c5_Row scene82; qcm_96c5_Vector scene83;
    qcm_96c5_Integer scene85_word; qcm_96c5_Scalar scene85_z;
    qcm_96c5_LutSample lut31;
};
qcm_96c5_MainInputs qcm_96c5_MainInputs_make(qcm_96c5_Numeric numeric, qcm_96c5_Row scene82, qcm_96c5_Vector scene83, qcm_96c5_Integer scene85_word, qcm_96c5_Scalar scene85_z, qcm_96c5_LutSample lut31) { qcm_96c5_MainInputs result_struct = {numeric, scene82, scene83, scene85_word, scene85_z, lut31}; return result_struct; }struct qcm_96c5_MainPlan {
    float lh; float raw_nl; float nh_abs; float roughness; float g;
    float directional; float3 light; qcm_96c5_LutRequest lut;
    uint enabled; uint computed; uint issues;
};
qcm_96c5_MainPlan qcm_96c5_MainPlan_make(float lh, float raw_nl, float nh_abs, float roughness, float g, float directional, float3 light, qcm_96c5_LutRequest lut, uint enabled, uint computed, uint issues) { qcm_96c5_MainPlan result_struct = {lh, raw_nl, nh_abs, roughness, g, directional, light, lut, enabled, computed, issues}; return result_struct; }qcm_96c5_MainPlan qcm_96c5_fail_main_plan(uint i) {
    return qcm_96c5_MainPlan_make(0.0,0.0,0.0,0.0,0.0,0.0,((float3)(0.0)),qcm_96c5_LutRequest_make(((float2)(0.0)),0.0,0u,i),0u,0u,i);
}
qcm_96c5_MainPlan qcm_96c5_main_plan(qcm_96c5_Surface s, qcm_96c5_Filtered f, qcm_96c5_View v, qcm_96c5_Front front, qcm_96c5_MainInputs p) {
    uint i = s.issues|f.issues|v.issues|front.issues|qcm_96c5_row(p.scene82);
    if ((s.computed!=1u || f.computed!=1u || v.computed!=1u || front.computed!=1u || i!=0u)) { return qcm_96c5_fail_main_plan(i|qcm_96c5_ISSUE_PRODUCER); }
    // Original scene82.w<-1 branch is genuinely inactive, no authored D0.
    if ((p.scene82.value.w< -1.0)) {
        return qcm_96c5_MainPlan_make(0.0,0.0,0.0,0.0,0.0,0.0,((float3)(0.0)),qcm_96c5_LutRequest_make(((float2)(0.0)),0.0,0u,0u),0u,1u,0u);
    }
    uint j = qcm_96c5_vector(p.scene83)|qcm_96c5_gate(p.scene85_word.gate)|qcm_96c5_scalar(p.scene85_z);
    if ((j!=0u)) { return qcm_96c5_fail_main_plan(j); }
    if ((!(p.scene82.value.w<0.0))) { return qcm_96c5_fail_main_plan(qcm_96c5_ISSUE_UNSUPPORTED); }
    // Negative w selects original visibility(1,1,1), not missing texture0.
    precise float multiplier = select(p.scene85_word.value==2u, 1.0, p.scene85_z.value);
    precise float g = multiplier*f.g;
    precise float roughness = 1.0-g;
    if ((!qcm_96c5_finite(g) || g<0.0 || g>1.0)) { return qcm_96c5_fail_main_plan(qcm_96c5_ISSUE_DOMAIN); }
    precise float3 hvec = p.scene82.value.xyz-v.incident_view;
    qcm_96c5_VectorResult hn = qcm_96c5_normalize(hvec);
    if ((hn.computed!=1u)) { return qcm_96c5_fail_main_plan(hn.issues); }
    precise float lh = qcm_96c5_dot(v.view,hn.value);
    precise float raw_nl = qcm_96c5_dot(p.scene82.value.xyz,s.normal);
    if ((!qcm_96c5_finite(raw_nl))) { return qcm_96c5_fail_main_plan(qcm_96c5_ISSUE_NONFINITE); }
    precise float sat_nl = qcm_96c5_sat(raw_nl);
    int recip_word = 2129859010-asint(1.0-s.occlusion);
    precise float occlusion_recip = asfloat(recip_word);
    precise float n2 = sat_nl*sat_nl;
    precise float directional = qcm_96c5_sat(n2*occlusion_recip)*sat_nl;
    precise float nh_abs = abs(qcm_96c5_dot(s.normal,hn.value));
    precise float3 light = front.scene30_x*p.scene83.value;
    if ((!qcm_96c5_finite(lh) || !qcm_96c5_finite(raw_nl) || !qcm_96c5_finite(nh_abs) ||
        !qcm_96c5_finite(directional) || !qcm_96c5_finite3(light))) { return qcm_96c5_fail_main_plan(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_MainPlan_make(lh,raw_nl,nh_abs,roughness,g,directional,light,qcm_96c5_lut_request(raw_nl,g),1u,1u,0u);
}
qcm_96c5_VectorResult qcm_96c5_main(qcm_96c5_Surface s, qcm_96c5_View v, qcm_96c5_MainPlan plan, qcm_96c5_MainInputs p) {
    uint i = s.issues|v.issues|plan.issues;
    if ((s.computed!=1u || v.computed!=1u || plan.computed!=1u || i!=0u)) { return qcm_96c5_fail_vector(i|qcm_96c5_ISSUE_PRODUCER); }
    if ((plan.enabled==0u)) { return qcm_96c5_VectorResult_make(((float3)(0.0)),1u,0u); }
    uint li = qcm_96c5_lut(p.lut31,plan.lut);
    if ((li!=0u)) { return qcm_96c5_fail_vector(li); }
    precise float rough = plan.roughness;
    precise float r2 = rough*rough;
    precise float shape = max(asfloat(0x3f0ccccdu)-rough*asfloat(0x3e4ccccdu),1.25-rough*asfloat(0x3fcccccdu));
    precise float num = (min(r2*4.0,1.0)+plan.nh_abs)*shape;
    precise float den = plan.nh_abs+asfloat(0x3ccccccdu);
    if ((!qcm_96c5_finite(den) || den==0.0)) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_DOMAIN); }
    precise float a = (plan.lh*plan.lh)*(num/den);
    qcm_96c5_ScalarResult nl = qcm_96c5_main_nl_power(plan.raw_nl,p.numeric);
    qcm_96c5_ScalarResult nv = qcm_96c5_main_nv_power(v.raw_nv,p.numeric);
    uint pi = nl.issues|nv.issues;
    if ((nl.computed!=1u || nv.computed!=1u || pi!=0u)) { return qcm_96c5_fail_vector(pi|qcm_96c5_ISSUE_PRODUCER); }
    precise float c0 = (1.0-nl.value)*asfloat(0x3f866666u);
    precise float c = c0*(1.0-nv.value);
    precise float mr = (a-c)*rough;
    precise float base_micro = (c+r2*asfloat(0x3ec28f5cu))+mr;
    precise float micro = (1.0-base_micro)*s.micro_override+base_micro;
    // Current raw bit18clear means highlight_weight=0. Unsupported forged
    // surface cannot silently skip an original positive-highlight branch.
    if ((s.highlight_weight!=0.0 || s.coat!=0.0)) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_UNSUPPORTED); }
    precise float3 energy = p.lut31.rgba.z*s.f0+((float3)(p.lut31.rgba.w));
    precise float energy_scale = 1.0-max(energy.x,max(energy.y,energy.z));
    qcm_96c5_ScalarResult material = qcm_96c5_material_power(1.0-plan.lh,s.material_h);
    if ((material.computed!=1u)) { return qcm_96c5_fail_vector(material.issues|qcm_96c5_ISSUE_PRODUCER); }
    precise float amount = material.value*s.material_weight;
    precise float residual = 1.0-amount;
    precise float fac0 = energy_scale*plan.directional;
    precise float factor = fac0*residual;
    precise float3 color0 = micro*plan.light;
    precise float3 color = color0*factor;
    precise float3 limited = min(color,((float3)(32255.0)));
    precise float3 d = limited*s.coverage;
    if ((!qcm_96c5_finite(micro) || !qcm_96c5_finite3(energy) || !qcm_96c5_finite(factor) ||
        !qcm_96c5_finite3(color0) || !qcm_96c5_finite3(color) || !qcm_96c5_finite3(d))) { return qcm_96c5_fail_vector(qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_VectorResult_make(d,1u,0u);
}

struct qcm_96c5_DResult { float3 incoming_d; uint computed; uint issues; };
qcm_96c5_DResult qcm_96c5_DResult_make(float3 incoming_d, uint computed, uint issues) { qcm_96c5_DResult result_struct = {incoming_d, computed, issues}; return result_struct; }qcm_96c5_DResult qcm_96c5_d(qcm_96c5_Surface s, qcm_96c5_Ambient ambient, qcm_96c5_VectorResult main, qcm_96c5_Integer local_count) {
    uint i = s.issues|ambient.issues|main.issues|qcm_96c5_gate(local_count.gate);
    if ((s.computed!=1u || ambient.computed!=1u || main.computed!=1u || i!=0u)) { return qcm_96c5_DResult_make(((float3)(0.0)),0u,i|qcm_96c5_ISSUE_PRODUCER); }
    if ((local_count.value!=0u)) { return qcm_96c5_DResult_make(((float3)(0.0)),0u,qcm_96c5_ISSUE_UNSUPPORTED); }
    // Main cap*coverage then +ambient; original local count0 adds no term.
    precise float3 value = main.value+ambient.d;
    if ((!qcm_96c5_finite3(value))) { return qcm_96c5_DResult_make(((float3)(0.0)),0u,qcm_96c5_ISSUE_NONFINITE); }
    return qcm_96c5_DResult_make(value,1u,0u);
}
struct qcm_96c5_Target1 { float4 rgba; uint computed; uint issues; };
qcm_96c5_Target1 qcm_96c5_Target1_make(float4 rgba, uint computed, uint issues) { qcm_96c5_Target1 result_struct = {rgba, computed, issues}; return result_struct; }qcm_96c5_Target1 qcm_96c5_target1(qcm_96c5_Surface s, qcm_96c5_DResult d, qcm_96c5_Scalar entity_e, qcm_96c5_Gate ordinary) {
    uint i = s.issues|d.issues|qcm_96c5_scalar(entity_e)|qcm_96c5_gate(ordinary);
    if ((s.computed!=1u || d.computed!=1u || i!=0u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,i|qcm_96c5_ISSUE_PRODUCER); }
    if ((!qcm_96c5_finite3(s.cd) || any(s.cd<((float3)(0.0))) || !qcm_96c5_finite(s.mark))) {
        return qcm_96c5_Target1_make(((float4)(0.0)),0u,qcm_96c5_ISSUE_DOMAIN);
    }
    precise float er = entity_e.value*d.incoming_d.x;
    precise float eg = entity_e.value*d.incoming_d.y;
    precise float eb = entity_e.value*d.incoming_d.z;
    precise float sr = sqrt(s.cd.x);
    precise float sg = sqrt(s.cd.y);
    precise float sb = sqrt(s.cd.z);
    precise float r = er*sr;
    precise float g = eg*sg;
    precise float b = sb*eb; // original B order differs from R/G.
    precise float3 limited = min(float3(r, g, b),((float3)(32255.0)));
    if ((!qcm_96c5_finite3(float3(er, eg, eb)) || !qcm_96c5_finite3(float3(r, g, b)))) {
        return qcm_96c5_Target1_make(((float4)(0.0)),0u,qcm_96c5_ISSUE_NONFINITE);
    }
    precise float3 marked = select(s.mark>=1.0, ((float3)(0.0)), limited);
    return qcm_96c5_Target1_make(float4(marked, 0.0),1u,0u);
}

struct qcm_96c5_ProducerInputs {
    qcm_96c5_SurfaceInputs surface; qcm_96c5_FilterInputs filter_inputs;
    qcm_96c5_Vector camera_relative_position; qcm_96c5_FrontInputs front_inputs;
    qcm_96c5_AmbientInputs ambient_inputs; qcm_96c5_MainInputs main_inputs;
    qcm_96c5_Integer local_count; qcm_96c5_Scalar entity_e;
};// Closed bounded source D route. The caller obtains both actual LUT samples
// from the exported request functions using these same prefix results.
// No incomingD, finalRGB, generic BRDF, or success payload is accepted here.
qcm_96c5_Target1 qcm_96c5_produce(qcm_96c5_ProducerInputs p) {
    uint seam_issues = qcm_96c5_vector(p.surface.geometric_normal) |
        qcm_96c5_vector(p.filter_inputs.geometric_normal) |
        qcm_96c5_vector(p.camera_relative_position) |
        qcm_96c5_vector(p.ambient_inputs.camera_relative_position);
    if ((seam_issues!=0u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,seam_issues); }
    if ((!all(p.surface.geometric_normal.value==p.filter_inputs.geometric_normal.value) ||
        !all(p.camera_relative_position.value==p.ambient_inputs.camera_relative_position.value))) {
        return qcm_96c5_Target1_make(((float4)(0.0)),0u,qcm_96c5_ISSUE_QUALIFICATION);
    }
    qcm_96c5_Surface s = qcm_96c5_surface(p.surface);
    if ((s.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,s.issues); }
    qcm_96c5_Filtered f = qcm_96c5_filtered(s,p.filter_inputs);
    if ((f.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,f.issues); }
    qcm_96c5_View v = qcm_96c5_view(s,p.camera_relative_position);
    if ((v.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,v.issues); }
    qcm_96c5_Front front = qcm_96c5_front(p.front_inputs);
    if ((front.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,front.issues); }
    qcm_96c5_Ambient ambient = qcm_96c5_ambient(s,f,v,front,p.ambient_inputs);
    if ((ambient.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,ambient.issues); }
    qcm_96c5_MainPlan main_plan = qcm_96c5_main_plan(s,f,v,front,p.main_inputs);
    if ((main_plan.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,main_plan.issues); }
    qcm_96c5_VectorResult main = qcm_96c5_main(s,v,main_plan,p.main_inputs);
    if ((main.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,main.issues); }
    qcm_96c5_DResult d = qcm_96c5_d(s,ambient,main,p.local_count);
    if ((d.computed!=1u)) { return qcm_96c5_Target1_make(((float4)(0.0)),0u,d.issues); }
    return qcm_96c5_target1(s,d,p.entity_e,p.surface.scope.ordinary);
}