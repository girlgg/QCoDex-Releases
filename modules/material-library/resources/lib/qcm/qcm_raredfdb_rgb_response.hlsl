// Complete value records and forward-used function declarations.
struct qcm_RaredfdbRgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_RaredfdbRgbResponse qcm_RaredfdbRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_raredfdb_rgb_finite(float x);
qcm_RaredfdbRgbResponse qcm_raredfdb_rgb_response(float3 c, float s);
// Own PS dfdba3f72fe28ace0888f713d7c6cf6c9f8d1ad9f34aa2858328350a4f378476.
// Physical F4800--4820, SSA3892..3912; C3875/3876/3877 and S3881 are independent inputs.
// Caller sampled preview carriers have origin1; this is not a native post-scene-phi assertion.

qcm_RaredfdbRgbResponse qcm_RaredfdbRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_RaredfdbRgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_raredfdb_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_RaredfdbRgbResponse qcm_raredfdb_rgb_response(float3 c, float s) {
    if (!qcm_raredfdb_rgb_finite(c.x)||!qcm_raredfdb_rgb_finite(c.y)
        ||!qcm_raredfdb_rgb_finite(c.z)||!qcm_raredfdb_rgb_finite(s)) {
        return qcm_RaredfdbRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3892 = s + -0.10000000149011612;
    precise float v3893 = clamp(v3892,0.0,1.0);
    precise float v3894 = v3893 * 1.1111111640930176;
    precise float v3895 = min(s,0.10000000149011612);
    precise float v3896 = 1.0 - v3894;
    precise float v3897 = clamp(v3896,0.0,1.0);
    precise float v3898 = v3897 * c.x;
    precise float v3899 = v3897 * c.y;
    precise float v3900 = v3897 * c.z;
    precise float v3901 = clamp(v3898,0.0,1.0);
    precise float v3902 = clamp(v3899,0.0,1.0);
    precise float v3903 = clamp(v3900,0.0,1.0);
    precise float v3904 = v3894 * c.x;
    precise float v3905 = v3894 * c.y;
    precise float v3906 = v3894 * c.z;
    precise float v3907 = v3904 + v3895;
    precise float v3908 = v3905 + v3895;
    precise float v3909 = v3906 + v3895;
    precise float v3910 = clamp(v3907,0.0,1.0);
    precise float v3911 = clamp(v3908,0.0,1.0);
    precise float v3912 = clamp(v3909,0.0,1.0);
    // Explicit finite cut rejects overflow before clamped storage can conceal it.
    if (!qcm_raredfdb_rgb_finite(v3904)||!qcm_raredfdb_rgb_finite(v3905)
        ||!qcm_raredfdb_rgb_finite(v3906)||!qcm_raredfdb_rgb_finite(v3907)
        ||!qcm_raredfdb_rgb_finite(v3908)||!qcm_raredfdb_rgb_finite(v3909)) {
        return qcm_RaredfdbRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_RaredfdbRgbResponse_make(float3(v3901, v3902, v3903),float3(v3910, v3911, v3912),1u,0u);
}