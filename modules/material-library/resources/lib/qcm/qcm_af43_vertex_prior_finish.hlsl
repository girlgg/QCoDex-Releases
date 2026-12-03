// requires: qcm_af43_original_prior_environment, qcm_af43_uv
// Complete value records and forward-used function declarations.
struct qcm_af43_VertexPriorSource {
    float4 luma3210_13; float3 irradiance3214_16; float3 normal730;
    float3 self_local837; float4 quaternion337; float self595; float self596;
    uint instance1063; uint3 source_tags; uint computed; uint issues;
};
struct qcm_af43_VertexPrior {
    float3 irradz6; float3 highlight7; float3 selfvis8;
    float selfvis9_x; float selfvis11_x; uint computed; uint issues;
};
qcm_af43_VertexPriorSource qcm_af43_VertexPriorSource_make(float4 luma3210_13, float3 irradiance3214_16, float3 normal730, float3 self_local837, float4 quaternion337, float self595, float self596, uint instance1063, uint3 source_tags, uint computed, uint issues);
qcm_af43_VertexPrior qcm_af43_VertexPrior_make(float3 irradz6, float3 highlight7, float3 selfvis8, float selfvis9_x, float selfvis11_x, uint computed, uint issues);
qcm_af43_VertexPrior qcm_af43_vertex_prior_finish(qcm_af43_VertexPriorSource s);
// UNREGISTERED own bcaf3 VS terminal material-ambient/interpolant production.
// Source endpoint structs are not UI inputs and do not qualify an authored terminal colour.
// Upstream SH volume / analytic-light producer and real interpolation must own these fields.

qcm_af43_VertexPriorSource qcm_af43_VertexPriorSource_make(float4 luma3210_13, float3 irradiance3214_16, float3 normal730, float3 self_local837, float4 quaternion337, float self595, float self596, uint instance1063, uint3 source_tags, uint computed, uint issues) { qcm_af43_VertexPriorSource result_struct = {luma3210_13, irradiance3214_16, normal730, self_local837, quaternion337, self595, self596, instance1063, source_tags, computed, issues}; return result_struct; }

qcm_af43_VertexPrior qcm_af43_VertexPrior_make(float3 irradz6, float3 highlight7, float3 selfvis8, float selfvis9_x, float selfvis11_x, uint computed, uint issues) { qcm_af43_VertexPrior result_struct = {irradz6, highlight7, selfvis8, selfvis9_x, selfvis11_x, computed, issues}; return result_struct; }
qcm_af43_VertexPrior qcm_af43_vertex_prior_finish(qcm_af43_VertexPriorSource s) {
    qcm_af43_VertexPrior r = qcm_af43_VertexPrior_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0.0,0.0,0u,0u);
    r.issues=qcm_af43_gate(s.source_tags,1u); if (r.issues!=0u) {return r;}
    if (s.computed!=1u || s.issues!=0u) {r.issues=s.issues|32u;return r;}
    if (!qcm_af43_prior_finite4(s.luma3210_13) || !qcm_af43_finite3(s.irradiance3214_16)
        || !qcm_af43_finite3(s.normal730) || !qcm_af43_finite3(s.self_local837)
        || !qcm_af43_prior_finite4(s.quaternion337) || !qcm_af43_finite(s.self595)
        || !qcm_af43_finite(s.self596)) {r.issues=4u;return r;}
    precise float v3217 = s.luma3210_13.w*asfloat(0xbf26c6bdu);
    precise float v3218 = s.luma3210_13.y*asfloat(0xbf26c6bdu);
    precise float v3219 = s.luma3210_13.z*asfloat(0x3f26c6bdu);
    precise float3 direction = float3(v3217, v3218, v3219);
    precise float v3220 = dot(direction,s.normal730);
    precise float v3221 = s.luma3210_13.x*asfloat(0x3f906ebbu);
    precise float v3222 = s.luma3210_13.x*asfloat(0x40106ebbu);
    precise float v3223 = v3222-v3220;
    precise float v3224 = v3221*v3221; precise float v3225 = dot(direction,direction); precise float v3226 = v3224-v3225;
    precise float v3227 = v3223*v3223; precise float v3228 = v3226*3.0; precise float v3229 = v3227-v3228;
    if (!qcm_af43_finite(v3220) || !qcm_af43_finite(v3229)) {r.issues=4u;return r;}
    if (v3229<0.0 || v3220==0.0) {r.issues=8u;return r;}
    precise float v3230 = sqrt(v3229); precise float v3231 = v3223-v3230;
    precise float v3232 = v3231*asfloat(0x3eaaaaabu);
    precise float v3233 = max(v3232,0.0); precise float v3234 = min(v3233,v3220);
    precise float3 v3235 = v3234*s.normal730; precise float3 v3238 = direction-v3235;
    // Original reciprocal executes before select; a zero denominator is not silently replaced.
    precise float v3242 = 1.0/v3220; precise float v3243 = select(v3220>0.0, v3242, 0.0);
    precise float3 v3244 = v3238*v3243; precise float3 v3247 = max(v3244,((float3)(-20.0))); precise float3 v3250 = min(v3247,((float3)(20.0)));
    precise float4 q = s.quaternion337; precise float3 v = s.self_local837;
    precise float v3253 = v.z*q.y; precise float v3254 = v.y*q.z; precise float v3255 = v3253-v3254;
    precise float v3256 = v.x*q.z; precise float v3257 = v.z*q.x; precise float v3258 = v3256-v3257;
    precise float v3259 = v.y*q.x; precise float v3260 = v.x*q.y; precise float v3261 = v3259-v3260;
    precise float v3262 = v3255*2.0; precise float v3263 = v3258*2.0; precise float v3264 = v3261*2.0;
    precise float v3265 = v3262*q.w; precise float v3266 = v3263*q.w; precise float v3267 = v3264*q.w;
    precise float v3268 = v3265+v.x; precise float v3269 = v3266+v.y; precise float v3270 = v3267+v.z;
    precise float v3271 = v3264*q.y; precise float v3272 = v3263*q.z; precise float v3273 = v3271-v3272;
    precise float v3274 = v3262*q.z; precise float v3275 = v3264*q.x; precise float v3276 = v3274-v3275;
    precise float v3277 = v3263*q.x; precise float v3278 = v3262*q.y; precise float v3279 = v3277-v3278;
    precise float v3280 = v3268+v3273; precise float v3281 = v3269+v3276; precise float v3282 = v3270+v3279;
    precise float3 selfvec = float3(v3280, v3281, v3282); precise float v3283 = dot(selfvec,selfvec);
    if (!qcm_af43_finite(v3283) || v3283<=0.0) {r.issues=8u;return r;}
    precise float v3284 = rsqrt(v3283); precise float3 v3285 = v3284*selfvec;
    precise float v3311 = -s.irradiance3214_16.x;
    precise float v3312 = select((s.instance1063&262144u)!=0u, v3311, s.irradiance3214_16.x);
    if (!qcm_af43_finite(v3242) || !qcm_af43_finite3(v3244) || !qcm_af43_finite3(v3250)
        || !qcm_af43_finite3(v3285)) {r.issues=4u;return r;}
    r.irradz6=float3(v3312, s.irradiance3214_16.yz);
    r.highlight7=v3250; r.selfvis8=v3285; r.selfvis9_x=s.self596; r.selfvis11_x=s.self595;
    r.computed=1u;return r;
}