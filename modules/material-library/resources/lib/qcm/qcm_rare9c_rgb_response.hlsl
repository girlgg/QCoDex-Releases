// Complete value records and forward-used function declarations.
struct qcm_Rare9cRgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare9cRgbResponse qcm_Rare9cRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare9c_rgb_finite(float x);
qcm_Rare9cRgbResponse qcm_rare9c_rgb_response(float3 c, float s);
// Own PS9c8338 RGB response; exact own F4692--4712 / SSA3805..3825.
// C/S are this caller's existing sampled preview carriers (origin1), not native post-weather values.
// All material-specific Log, MFP, amount, film, lights and RT consumers remain outside this bounded leaf.

qcm_Rare9cRgbResponse qcm_Rare9cRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare9cRgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare9c_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare9cRgbResponse qcm_rare9c_rgb_response(float3 c, float s) {
    if (!qcm_rare9c_rgb_finite(c.x)||!qcm_rare9c_rgb_finite(c.y)
        ||!qcm_rare9c_rgb_finite(c.z)||!qcm_rare9c_rgb_finite(s)) {
        return qcm_Rare9cRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3805 = s + -0.10000000149011612;
    precise float v3806 = clamp(v3805,0.0,1.0);
    precise float v3807 = v3806 * 1.1111111640930176;
    precise float v3808 = min(s,0.10000000149011612);
    precise float v3809 = 1.0 - v3807;
    precise float v3810 = clamp(v3809,0.0,1.0);
    precise float v3811 = v3810 * c.x;
    precise float v3812 = v3810 * c.y;
    precise float v3813 = v3810 * c.z;
    precise float v3814 = clamp(v3811,0.0,1.0);
    precise float v3815 = clamp(v3812,0.0,1.0);
    precise float v3816 = clamp(v3813,0.0,1.0);
    precise float v3817 = v3807 * c.x;
    precise float v3818 = v3807 * c.y;
    precise float v3819 = v3807 * c.z;
    precise float v3820 = v3817 + v3808;
    precise float v3821 = v3818 + v3808;
    precise float v3822 = v3819 + v3808;
    precise float v3823 = clamp(v3820,0.0,1.0);
    precise float v3824 = clamp(v3821,0.0,1.0);
    precise float v3825 = clamp(v3822,0.0,1.0);
    // Reject nonfinite pre-saturation carriers; never consume failed zero storage.
    if (!qcm_rare9c_rgb_finite(v3817)||!qcm_rare9c_rgb_finite(v3818)
        ||!qcm_rare9c_rgb_finite(v3819)||!qcm_rare9c_rgb_finite(v3820)
        ||!qcm_rare9c_rgb_finite(v3821)||!qcm_rare9c_rgb_finite(v3822)) {
        return qcm_Rare9cRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare9cRgbResponse_make(float3(v3814, v3815, v3816),float3(v3823, v3824, v3825),1u,0u);
}