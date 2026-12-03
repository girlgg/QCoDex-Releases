// Complete value records and forward-used function declarations.
struct qcm_RareA916RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_RareA916RgbResponse qcm_RareA916RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rarea916_rgb_finite(float x);
qcm_RareA916RgbResponse qcm_rarea916_rgb_response(float3 c, float s);
// Own PSa916dcd4 RGB response; exact own F4389--4409 / SSA3554..3574.
// C/S are this caller's existing sampled preview carriers (origin1), not native post-weather values.
// All material-specific Log, MFP, amount, film, lights and RT consumers remain outside this bounded leaf.

qcm_RareA916RgbResponse qcm_RareA916RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_RareA916RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rarea916_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_RareA916RgbResponse qcm_rarea916_rgb_response(float3 c, float s) {
    if (!qcm_rarea916_rgb_finite(c.x)||!qcm_rarea916_rgb_finite(c.y)
        ||!qcm_rarea916_rgb_finite(c.z)||!qcm_rarea916_rgb_finite(s)) {
        return qcm_RareA916RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3554 = s + -0.10000000149011612;
    precise float v3555 = clamp(v3554,0.0,1.0);
    precise float v3556 = v3555 * 1.1111111640930176;
    precise float v3557 = min(s,0.10000000149011612);
    precise float v3558 = 1.0 - v3556;
    precise float v3559 = clamp(v3558,0.0,1.0);
    precise float v3560 = v3559 * c.x;
    precise float v3561 = v3559 * c.y;
    precise float v3562 = v3559 * c.z;
    precise float v3563 = clamp(v3560,0.0,1.0);
    precise float v3564 = clamp(v3561,0.0,1.0);
    precise float v3565 = clamp(v3562,0.0,1.0);
    precise float v3566 = v3556 * c.x;
    precise float v3567 = v3556 * c.y;
    precise float v3568 = v3556 * c.z;
    precise float v3569 = v3566 + v3557;
    precise float v3570 = v3567 + v3557;
    precise float v3571 = v3568 + v3557;
    precise float v3572 = clamp(v3569,0.0,1.0);
    precise float v3573 = clamp(v3570,0.0,1.0);
    precise float v3574 = clamp(v3571,0.0,1.0);
    // Reject nonfinite pre-saturation carriers; never consume failed zero storage.
    if (!qcm_rarea916_rgb_finite(v3566)||!qcm_rarea916_rgb_finite(v3567)
        ||!qcm_rarea916_rgb_finite(v3568)||!qcm_rarea916_rgb_finite(v3569)
        ||!qcm_rarea916_rgb_finite(v3570)||!qcm_rarea916_rgb_finite(v3571)) {
        return qcm_RareA916RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_RareA916RgbResponse_make(float3(v3563, v3564, v3565),float3(v3572, v3573, v3574),1u,0u);
}