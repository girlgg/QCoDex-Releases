// Complete value records and forward-used function declarations.
struct qcm_RareA8adRgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_RareA8adRgbResponse qcm_RareA8adRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rarea8ad_rgb_finite(float x);
qcm_RareA8adRgbResponse qcm_rarea8ad_rgb_response(float3 c, float s);
// Own PSa8ad45c6 RGB response; exact own F4218--4238 / SSA3408..3428.
// C/S are this caller's existing sampled preview carriers (origin1), not native post-weather values.
// All material-specific Log, MFP, amount, film, lights and RT consumers remain outside this bounded leaf.

qcm_RareA8adRgbResponse qcm_RareA8adRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_RareA8adRgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rarea8ad_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_RareA8adRgbResponse qcm_rarea8ad_rgb_response(float3 c, float s) {
    if (!qcm_rarea8ad_rgb_finite(c.x)||!qcm_rarea8ad_rgb_finite(c.y)
        ||!qcm_rarea8ad_rgb_finite(c.z)||!qcm_rarea8ad_rgb_finite(s)) {
        return qcm_RareA8adRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3408 = s + -0.10000000149011612;
    precise float v3409 = clamp(v3408,0.0,1.0);
    precise float v3410 = v3409 * 1.1111111640930176;
    precise float v3411 = min(s,0.10000000149011612);
    precise float v3412 = 1.0 - v3410;
    precise float v3413 = clamp(v3412,0.0,1.0);
    precise float v3414 = v3413 * c.x;
    precise float v3415 = v3413 * c.y;
    precise float v3416 = v3413 * c.z;
    precise float v3417 = clamp(v3414,0.0,1.0);
    precise float v3418 = clamp(v3415,0.0,1.0);
    precise float v3419 = clamp(v3416,0.0,1.0);
    precise float v3420 = v3410 * c.x;
    precise float v3421 = v3410 * c.y;
    precise float v3422 = v3410 * c.z;
    precise float v3423 = v3420 + v3411;
    precise float v3424 = v3421 + v3411;
    precise float v3425 = v3422 + v3411;
    precise float v3426 = clamp(v3423,0.0,1.0);
    precise float v3427 = clamp(v3424,0.0,1.0);
    precise float v3428 = clamp(v3425,0.0,1.0);
    // Reject nonfinite pre-saturation carriers; never consume failed zero storage.
    if (!qcm_rarea8ad_rgb_finite(v3420)||!qcm_rarea8ad_rgb_finite(v3421)
        ||!qcm_rarea8ad_rgb_finite(v3422)||!qcm_rarea8ad_rgb_finite(v3423)
        ||!qcm_rarea8ad_rgb_finite(v3424)||!qcm_rarea8ad_rgb_finite(v3425)) {
        return qcm_RareA8adRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_RareA8adRgbResponse_make(float3(v3417, v3418, v3419),float3(v3426, v3427, v3428),1u,0u);
}