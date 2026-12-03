// Complete value records and forward-used function declarations.
struct qcm_Rare1aSide {
    float thickness; float3 mfp; float amount; float amount_scale;
    float film; float rho; uint computed; uint issues;
};
struct qcm_Rare1aBeer { float3 value; uint computed; uint issues; };
bool qcm_rare1a_optical_finite(float x);
qcm_Rare1aSide qcm_Rare1aSide_make(float thickness, float3 mfp, float amount, float amount_scale, float film, float rho, uint computed, uint issues);
qcm_Rare1aBeer qcm_Rare1aBeer_make(float3 value, uint computed, uint issues);
bool qcm_rare1a_finite3(float3 v);
uint qcm_rare1a_log_tag(float x);
float qcm_rare1a_tagged_log2(float x, uint tag);
float qcm_rare1a_tagged_exp2(float x, uint tag);
qcm_Rare1aSide qcm_rare1a_side(uint4 words0, uint4 words1, uint4 words2, float4 sampled);
qcm_Rare1aBeer qcm_rare1a_beer(uint4 words0, uint4 words1, qcm_Rare1aSide side, float3 sampled);
qcm_Rare1aBeer qcm_rare1a_view_beer(float3 t, float nv);
// Private bounded source reference. No asset qualification, material call or native equivalence is implied.
bool qcm_rare1a_optical_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }


// Unregistered pure Own1a Side/Beer reference: original d6763b20 F2910..2964,
// F3048..3099 and F11718..11731. Caller UV/basis/SamplerState qualification is
// independent. This is not the source post-wet/full-light pipeline.

qcm_Rare1aSide qcm_Rare1aSide_make(float thickness, float3 mfp, float amount, float amount_scale, float film, float rho, uint computed, uint issues) { qcm_Rare1aSide result_struct = {thickness, mfp, amount, amount_scale, film, rho, computed, issues}; return result_struct; }

qcm_Rare1aBeer qcm_Rare1aBeer_make(float3 value, uint computed, uint issues) { qcm_Rare1aBeer result_struct = {value, computed, issues}; return result_struct; }
bool qcm_rare1a_finite3(float3 v) {
    return qcm_rare1a_optical_finite(v.x)&&qcm_rare1a_optical_finite(v.y)&&qcm_rare1a_optical_finite(v.z);
}
// OwnBeer783 (user-approved 2026-10-09, Own1a initial/view Beer only): an exact
// signed-zero Log operand is carried as integer tag NEG_INF; with a strictly
// positive finite scale it stays NEG_INF and the original Exp node yields +0.
// No WGSL infinity, epsilon or clamp is produced; negative bases still fail.
static const uint qcm_rare1a_LOG_FINITE =0u;
static const uint qcm_rare1a_LOG_NEG_INF =1u;
uint qcm_rare1a_log_tag(float x) { return select(x==0.0, qcm_rare1a_LOG_NEG_INF, qcm_rare1a_LOG_FINITE); }
float qcm_rare1a_tagged_log2(float x, uint tag) { return select(tag==qcm_rare1a_LOG_NEG_INF, 0.0, log2(x)); }
float qcm_rare1a_tagged_exp2(float x, uint tag) { return select(tag==qcm_rare1a_LOG_NEG_INF, 0.0, exp2(x)); }
qcm_Rare1aSide qcm_rare1a_side(uint4 words0, uint4 words1, uint4 words2, float4 sampled) {
    qcm_Rare1aSide r = qcm_Rare1aSide_make(0.0,((float3)(0.0)),0.0,0.0,0.0,0.0,0u,0u);
    // FLAGS507904 admits the original Side sample. All own38 are in this domain.
    if ((words0.x&507904u)==0u) {r.issues=8u;return r;}
    if (!qcm_rare1a_finite3(sampled.rgb)||!qcm_rare1a_optical_finite(sampled.a)) {r.issues=4u;return r;}
    bool v1851 = (words0.x&16777216u)!=0u;
    precise float v2259 = select(v1851, 1.0, sampled.r);
    precise float v2260 = select(v1851, 1.0, sampled.b);
    if ((words0.x&65536u)!=0u) {
        precise float v1858 = float((words1.x>>16u)&255u);
        precise float v2262 = select(v1851, sampled.b, sampled.g);
        precise float v2263 = select(v1851, sampled.r, sampled.g);
        precise float v2264 = v1858*0.007843137718737125;
        precise float v2265 = v2263*v2264;
        precise float v2266 = sampled.g*v2264;
        precise float v2267 = v2262*v2264;
        r.mfp=float3(v2265, v2266, v2267);
    }
    r.thickness=0.003921568859368563;
    if ((words0.x&16384u)!=0u) {
        precise float v1861 = float2(f16tof32(((words1.z<<4u)&32752u) & 65535u), f16tof32(((words1.z<<4u)&32752u) >> 16u)).x;
        if (!qcm_rare1a_optical_finite(v1861)) {r.issues=4u;return r;}
        precise float v2273 = sampled.a*v1861;
        if (!qcm_rare1a_optical_finite(v2273)) {r.issues=4u;return r;}
        r.thickness=max(v2273,0.003921568859368563);
    }
    if ((words0.x&131072u)!=0u) {
        precise float v1864 = float(words1.x>>24u)*0.003921568859368563;
        precise float v1882 = float2(f16tof32((words2.x) & 65535u), f16tof32((words2.x) >> 16u)).x;
        precise float v2278 = v1864*v2259;
        precise float v2279 = v2260*v1882;
        precise float v2280 = select((words0.y&2097152u)!=0u, v2279, v1882);
        if (!qcm_rare1a_optical_finite(v1882)||!qcm_rare1a_optical_finite(v2279)) {r.issues=4u;return r;}
        r.amount=v2278;r.amount_scale=v2280;
    }
    // Original v2284 is evaluated before its independent select, even when bit18=0.
    precise float v1870 = float2(f16tof32(((words1.y>>22u)<<5u) & 65535u), f16tof32(((words1.y>>22u)<<5u) >> 16u)).x;
    precise float v2284 = v2260*v1870;
    if (!qcm_rare1a_optical_finite(v1870)||!qcm_rare1a_optical_finite(v2284)) {r.issues=4u;return r;}
    r.rho=select((words0.x&262144u)!=0u, v2284, 0.0);
    if ((words0.x&32768u)!=0u) {
        precise float v1875 = float2(f16tof32((words1.w) & 65535u), f16tof32((words1.w) >> 16u)).x;
        precise float v1877 = float2(f16tof32((words1.w) & 65535u), f16tof32((words1.w) >> 16u)).y;
        bool v2287 = v2260>0.0;
        precise float v2288 = v2260*v1875;
        precise float v2289 = v2288+v1877;
        if (!qcm_rare1a_optical_finite(v1875)||!qcm_rare1a_optical_finite(v1877)
            ||!qcm_rare1a_optical_finite(v2288)||!qcm_rare1a_optical_finite(v2289)) {r.issues=4u;return r;}
        r.film=select(v2287, v2289, 0.0);
    }
    if (!qcm_rare1a_finite3(r.mfp)||!qcm_rare1a_optical_finite(r.amount)||!qcm_rare1a_optical_finite(r.amount_scale)
        ||!qcm_rare1a_optical_finite(r.film)||!qcm_rare1a_optical_finite(r.rho)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}
qcm_Rare1aBeer qcm_rare1a_beer(uint4 words0, uint4 words1, qcm_Rare1aSide side, float3 sampled) {
    qcm_Rare1aBeer r = qcm_Rare1aBeer_make(((float3)(0.0)),0u,0u);
    if (side.computed!=1u||side.issues!=0u) {r.issues=side.issues|1u;return r;}
    if ((words0.x&8192u)==0u||(words0.z&4194304u)==0u) {r.issues=8u;return r;}
    if (!qcm_rare1a_finite3(sampled)||!qcm_rare1a_optical_finite(side.thickness)) {r.issues=4u;return r;}
    precise float v2363 = float(words0.w&255u)*0.003921568859368563;
    precise float v2367 = float((words0.w>>8u)&255u)*0.003921568859368563;
    precise float v2371 = float((words0.w>>16u)&255u)*0.003921568859368563;
    precise float v2372 = v2363*v2363;precise float v2373 = v2367*v2367;precise float v2374 = v2371*v2371;
    precise float v2380 = v2372*sampled.r;precise float v2381 = v2373*sampled.g;precise float v2382 = v2374*sampled.b;
    bool v2385 = (words0.z&4194304u)!=0u;
    precise float v2387 = select(v2385, side.thickness, 1.0);
    precise float v2392 = float2(f16tof32(((words1.z>>7u)&32752u) & 65535u), f16tof32(((words1.z>>7u)&32752u) >> 16u)).x;
    precise float v2393 = v2387*v2392;
    if (!qcm_rare1a_finite3(float3(v2380, v2381, v2382))||!qcm_rare1a_optical_finite(v2392)||!qcm_rare1a_optical_finite(v2393)) {r.issues=4u;return r;}
    // Negative bases remain outside the domain; exact zero uses the approved NEG_INF tag.
    if (v2380<0.0||v2381<0.0||v2382<0.0) {r.issues=8u;return r;}
    uint tag_r = qcm_rare1a_log_tag(v2380);uint tag_g = qcm_rare1a_log_tag(v2381);uint tag_b = qcm_rare1a_log_tag(v2382);
    // Tag propagation through the multiply requires a strictly positive finite exponent.
    if ((tag_r|tag_g|tag_b)!=qcm_rare1a_LOG_FINITE&&!(v2393>0.0)) {r.issues=8u;return r;}
    precise float v2394 = qcm_rare1a_tagged_log2(v2380,tag_r);precise float v2395 = qcm_rare1a_tagged_log2(v2381,tag_g);precise float v2396 = qcm_rare1a_tagged_log2(v2382,tag_b);
    precise float v2397 = v2393*v2394;precise float v2398 = v2393*v2395;precise float v2399 = v2396*v2393;
    if (!qcm_rare1a_finite3(float3(v2394, v2395, v2396))||!qcm_rare1a_finite3(float3(v2397, v2398, v2399))) {r.issues=4u;return r;}
    precise float v2400 = qcm_rare1a_tagged_exp2(v2397,tag_r);precise float v2401 = qcm_rare1a_tagged_exp2(v2398,tag_g);precise float v2402 = qcm_rare1a_tagged_exp2(v2399,tag_b);
    if (!qcm_rare1a_finite3(float3(v2400, v2401, v2402))) {r.issues=4u;return r;}
    precise float v2403 = max(v2400,0.0);precise float v2404 = max(v2401,0.0);precise float v2405 = max(v2402,0.0);
    r.value=float3(v2403, v2404, v2405);r.computed=1u;return r;
}
qcm_Rare1aBeer qcm_rare1a_view_beer(float3 t, float nv) {
    qcm_Rare1aBeer r = qcm_Rare1aBeer_make(((float3)(0.0)),0u,0u);
    if (!qcm_rare1a_finite3(t)||!qcm_rare1a_optical_finite(nv)) {r.issues=4u;return r;}
    if (any(t<((float3)(0.0)))||nv<0.0||nv>1.0) {r.issues=8u;return r;}
    uint tag_r = qcm_rare1a_log_tag(t.r);uint tag_g = qcm_rare1a_log_tag(t.g);uint tag_b = qcm_rare1a_log_tag(t.b);
    precise float v10130 = max(nv,0.0010000000474974513);
    precise float v10131 = 1.0/v10130; // strictly positive: preserves NEG_INF tags.
    precise float v10132 = qcm_rare1a_tagged_log2(t.r,tag_r);precise float v10133 = qcm_rare1a_tagged_log2(t.g,tag_g);precise float v10134 = qcm_rare1a_tagged_log2(t.b,tag_b);
    precise float v10135 = v10132*v10131;precise float v10136 = v10133*v10131;precise float v10137 = v10134*v10131;
    if (!qcm_rare1a_optical_finite(v10131)||!qcm_rare1a_finite3(float3(v10132, v10133, v10134))
        ||!qcm_rare1a_finite3(float3(v10135, v10136, v10137))) {r.issues=4u;return r;}
    precise float v10138 = qcm_rare1a_tagged_exp2(v10135,tag_r);precise float v10139 = qcm_rare1a_tagged_exp2(v10136,tag_g);precise float v10140 = qcm_rare1a_tagged_exp2(v10137,tag_b);
    if (!qcm_rare1a_finite3(float3(v10138, v10139, v10140))) {r.issues=4u;return r;}
    precise float v10141 = max(v10138,0.0);precise float v10142 = max(v10139,0.0);precise float v10143 = max(v10140,0.0);
    r.value=float3(v10141, v10142, v10143);r.computed=1u;return r;
}