// Complete value records and forward-used function declarations.
struct qcm_Rare7bfeRgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare7bfeRgbResponse qcm_Rare7bfeRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare7bfe_rgb_finite(float x);
qcm_Rare7bfeRgbResponse qcm_rare7bfe_rgb_response(float3 c, float s);
// Own PS 7bfe4e5e10e33ef7a15eb1d4d1031a91017e48a72a408eef12b107e98e0f102f.
// F4805--4825 / SSA3893..3913; C3873..3875/S3882 independent source inputs.
// Caller sampled-preview C/S are origin1, not original post-layer/scene phis.

qcm_Rare7bfeRgbResponse qcm_Rare7bfeRgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare7bfeRgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare7bfe_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare7bfeRgbResponse qcm_rare7bfe_rgb_response(float3 c, float s) {
    if (!qcm_rare7bfe_rgb_finite(c.x)||!qcm_rare7bfe_rgb_finite(c.y)||!qcm_rare7bfe_rgb_finite(c.z)||!qcm_rare7bfe_rgb_finite(s)) {
        return qcm_Rare7bfeRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3893 = s + -0.10000000149011612;
    precise float v3894 = clamp(v3893,0.0,1.0);
    precise float v3895 = v3894 * 1.1111111640930176;
    precise float v3896 = min(s,0.10000000149011612);
    precise float v3897 = 1.0 - v3895;
    precise float v3898 = clamp(v3897,0.0,1.0);
    precise float v3899 = v3898 * c.x;
    precise float v3900 = v3898 * c.y;
    precise float v3901 = v3898 * c.z;
    precise float v3902 = clamp(v3899,0.0,1.0);
    precise float v3903 = clamp(v3900,0.0,1.0);
    precise float v3904 = clamp(v3901,0.0,1.0);
    precise float v3905 = v3895 * c.x;
    precise float v3906 = v3895 * c.y;
    precise float v3907 = v3895 * c.z;
    precise float v3908 = v3905 + v3896;
    precise float v3909 = v3906 + v3896;
    precise float v3910 = v3907 + v3896;
    precise float v3911 = clamp(v3908,0.0,1.0);
    precise float v3912 = clamp(v3909,0.0,1.0);
    precise float v3913 = clamp(v3910,0.0,1.0);
    // Finite pre-saturation products/additions must not conceal overflow.
    if (!qcm_rare7bfe_rgb_finite(v3905)||!qcm_rare7bfe_rgb_finite(v3906)||!qcm_rare7bfe_rgb_finite(v3907)||!qcm_rare7bfe_rgb_finite(v3908)||!qcm_rare7bfe_rgb_finite(v3909)||!qcm_rare7bfe_rgb_finite(v3910)) {
        return qcm_Rare7bfeRgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare7bfeRgbResponse_make(float3(v3902, v3903, v3904),float3(v3911, v3912, v3913),1u,0u);
}