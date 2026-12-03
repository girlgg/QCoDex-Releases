// Own PS208 MAYHEM layer0 only; original implicit Sample becomes labelled preview SampleGrad.
// Source: 208cf227...e082 / text dfe25fae...71beb, physical L2745-L3014.
static const uint qcm_face208_MISSING =1u;
static const uint qcm_face208_NONFINITE =4u;
static const uint qcm_face208_DOMAIN =8u;
struct qcm_face208_Plan { float2 uv; float4 weights; float inv_total; float keep;
    uint colour_active; uint computed; uint issues; };
qcm_face208_Plan qcm_face208_Plan_make(float2 uv, float4 weights, float inv_total, float keep, uint colour_active, uint computed, uint issues) { qcm_face208_Plan result_struct = {uv, weights, inv_total, keep, colour_active, computed, issues}; return result_struct; }struct qcm_face208_Fold { float3 rgb; float2 xy; float occlusion; uint issues; };
qcm_face208_Fold qcm_face208_Fold_make(float3 rgb, float2 xy, float occlusion, uint issues) { qcm_face208_Fold result_struct = {rgb, xy, occlusion, issues}; return result_struct; }struct qcm_face208_Result { float3 rgb; float2 xy; float occlusion; uint computed; uint issues; };
qcm_face208_Result qcm_face208_Result_make(float3 rgb, float2 xy, float occlusion, uint computed, uint issues) { qcm_face208_Result result_struct = {rgb, xy, occlusion, computed, issues}; return result_struct; }bool qcm_face208_finite(float x) { return (asuint(x)&0x7f800000u)!=0x7f800000u; }
bool qcm_face208_finite2(float2 x) { return all((asuint(x)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u))); }
bool qcm_face208_finite3(float3 x) { return all((asuint(x)&((uint3)(0x7f800000u)))!=((uint3)(0x7f800000u))); }
bool qcm_face208_finite4(float4 x) { return all((asuint(x)&((uint4)(0x7f800000u)))!=((uint4)(0x7f800000u))); }
// Native %2120 and %2226 load the same immutable C8.z file field. Weights
// and derivatives are explicit preview inputs; they do not recover VS runtime.
qcm_face208_Plan qcm_face208_plan(uint flags_first, float radial_offset, float2 uv, float4 weights) {
    qcm_face208_Plan p = qcm_face208_Plan_make(((float2)(0.0)),((float4)(0.0)),0.0,0.0,0u,0u,0u);
    if (!qcm_face208_finite2(uv) || !qcm_face208_finite4(weights)) {
        p.issues=qcm_face208_NONFINITE; return p;
    }
    p.uv=uv;
    precise float radial = 1.0;
    if ((flags_first&32768u)!=0u) {
        if (!qcm_face208_finite(radial_offset)) { p.issues=qcm_face208_NONFINITE; return p; }
        precise float x0 = uv.x-0.5; // %2124
        precise float y0 = uv.y-0.5; // %2125
        precise float x1 = x0*2.0; // %2126
        precise float ux = x1+0.5; // %2127
        precise float y1 = y0+radial_offset; // %2132
        precise float y2 = y1*2.0; // %2133
        precise float uy = y2+0.5; // %2134
        precise float xx = x1*x1; precise float yy = y2*y2;
        precise float radius2 = yy+xx; // %2137, order retained
        if (!qcm_face208_finite2(float2(ux, uy)) || !qcm_face208_finite(radius2) || radius2<0.0) {
            p.issues=qcm_face208_NONFINITE|qcm_face208_DOMAIN; return p;
        }
        precise float radius = sqrt(radius2); precise float edge = 0.5-radius; precise float scaled = edge*32.0;
        if (!qcm_face208_finite(scaled)) { p.issues=qcm_face208_NONFINITE; return p; }
        radial=clamp(scaled,0.0,1.0); // original Saturate, not an added input clamp
        p.uv=float2(ux, uy);
    }
    p.weights=radial*weights; // %2146..2149
    precise float sum01 = weights.y+weights.x; precise float sum012 = sum01+weights.z;
    precise float sum0123 = sum012+weights.w; precise float total = radial*sum0123;
    if (!qcm_face208_finite4(p.weights) || !qcm_face208_finite(total)) {
        p.issues=qcm_face208_NONFINITE; return p;
    }
    precise float divisor = max(total,1.0); p.inv_total=1.0/divisor;
    precise float remainder = 1.0-total;
    if (!qcm_face208_finite(remainder) || !qcm_face208_finite(p.inv_total)) {
        p.issues=qcm_face208_NONFINITE; return p;
    }
    p.keep=clamp(remainder,0.0,1.0);
    p.colour_active=select((flags_first&65536u)!=0u && p.keep<1.0, 1u, 0u);
    p.computed=1u; return p;
}
uint qcm_face208_normal_active(qcm_face208_Plan p, uint flags_after) {
    return select(p.computed==1u && p.issues==0u && p.keep<1.0 && (flags_after&131072u)!=0u, 1u, 0u);
}
float2 qcm_face208_coord(qcm_face208_Plan p, uint tap) {
    precise float2 cell = float2(float(tap&1u), float(tap>>1u));
    precise float2 moved = cell+p.uv; return moved*0.5; // %2173..2176, %2240..2243; caller tap<4
}
qcm_face208_Fold qcm_face208_colour_fold(qcm_face208_Plan p, uint tap, float3 sampled, qcm_face208_Fold previous) {
    qcm_face208_Fold r = previous;
    if (tap>=4u || p.computed!=1u) { r.issues=r.issues|qcm_face208_DOMAIN|p.issues; return r; }
    if (!qcm_face208_finite3(sampled)) { r.issues=r.issues|qcm_face208_NONFINITE; return r; }
    precise float3 weighted = sampled*p.weights[tap];
    precise float3 rgb = weighted+previous.rgb; // original multiply then add, no FMA or lerp shortcut
    if (!qcm_face208_finite3(weighted) || !qcm_face208_finite3(rgb)) { r.issues=r.issues|qcm_face208_NONFINITE; return r; }
    r.rgb=rgb; return r;
}
// G/A -> diamond normal XY; B is occlusion (%1985/%2037 -> %2318/%2325), not smoothness.
// Normal-atlas R and colour-atlas alpha are not consumed or made new finite guards.
qcm_face208_Fold qcm_face208_normal_fold(qcm_face208_Plan p, uint tap, float3 sampled_gba, qcm_face208_Fold previous) {
    qcm_face208_Fold r = previous;
    if (tap>=4u || p.computed!=1u) { r.issues=r.issues|qcm_face208_DOMAIN|p.issues; return r; }
    if (!qcm_face208_finite3(sampled_gba)) { r.issues=r.issues|qcm_face208_NONFINITE; return r; }
    precise float g2 = sampled_gba.x*2.0; precise float u = g2-1.0;
    precise float a2 = sampled_gba.z*2.0; precise float v = a2-1.0;
    precise float sum = u+v; precise float x = sum*0.5;
    precise float difference = u-v; precise float y = difference*0.5;
    precise float z0 = 1.0-abs(x); precise float z = z0-abs(y);
    precise float3 xyz = float3(x, y, z); precise float length2 = dot(xyz,xyz);
    if (!qcm_face208_finite3(xyz) || !qcm_face208_finite(length2)) {
        r.issues=r.issues|qcm_face208_NONFINITE; return r;
    }
    if (!(length2>0.0)) { r.issues=r.issues|qcm_face208_DOMAIN; return r; }
    precise float inverse_length = rsqrt(length2);
    precise float nx = x*inverse_length; precise float ny = y*inverse_length;
    precise float wx = nx*p.weights[tap]; precise float wy = ny*p.weights[tap];
    precise float ax = wx+previous.xy.x; precise float ay = wy+previous.xy.y;
    precise float wo = p.weights[tap]*sampled_gba.y; precise float ao = wo+previous.occlusion;
    if (!qcm_face208_finite4(float4(inverse_length, wx, wy, wo)) || !qcm_face208_finite3(float3(ax, ay, ao))) {
        r.issues=r.issues|qcm_face208_NONFINITE; return r;
    }
    r.xy=float2(ax, ay); r.occlusion=ao; return r;
}
qcm_face208_Result qcm_face208_finish(qcm_face208_Plan p, uint normal_active, qcm_face208_Fold folded,
    float3 incoming_rgb, float2 incoming_xy, float incoming_occlusion) {
    qcm_face208_Result r = qcm_face208_Result_make(((float3)(0.0)),((float2)(0.0)),0.0,0u,p.issues|folded.issues);
    if (p.computed!=1u || r.issues!=0u) { return r; }
    if (normal_active>1u || p.colour_active>1u) { r.issues=qcm_face208_DOMAIN; return r; }
    if (!qcm_face208_finite3(incoming_rgb) || !qcm_face208_finite2(incoming_xy) || !qcm_face208_finite(incoming_occlusion)) {
        r.issues=qcm_face208_NONFINITE; return r;
    }
    precise float3 add_rgb = ((float3)(0.0)); precise float keep_rgb = 1.0;
    if (p.colour_active==1u) { add_rgb=folded.rgb*p.inv_total; keep_rgb=p.keep; }
    precise float2 add_xy = ((float2)(0.0)); precise float add_o = 0.0; precise float keep_n = 1.0;
    if (normal_active==1u) { add_xy=folded.xy*p.inv_total; add_o=folded.occlusion*p.inv_total; keep_n=p.keep; }
    precise float3 base_rgb = keep_rgb*incoming_rgb; r.rgb=base_rgb+add_rgb;
    precise float2 base_xy = keep_n*incoming_xy; r.xy=base_xy+add_xy;
    precise float base_o = keep_n*incoming_occlusion; r.occlusion=base_o+add_o;
    if (!qcm_face208_finite3(r.rgb) || !qcm_face208_finite2(r.xy) || !qcm_face208_finite(r.occlusion)) {
        r.issues=qcm_face208_NONFINITE; return r;
    }
    r.computed=1u; return r;
}
