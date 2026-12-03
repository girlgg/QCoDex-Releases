// Complete value records and forward-used function declarations.
struct qcm_Rare625RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare625RgbResponse qcm_Rare625RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare625_rgb_finite(float x);
qcm_Rare625RgbResponse qcm_rare625_rgb_response(float3 c, float s);
// Own PS 6258ceed5ba3c8b8f9e4aacbd79d7234d5151c097d717d2841dc1e428f5e936e.
// Physical F4949--4969, SSA4026..4046; C4000/4001/4002 and S4015 are independent inputs.
// Caller sampled preview carriers have origin1; this is not a native post-scene-phi assertion.

qcm_Rare625RgbResponse qcm_Rare625RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare625RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare625_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare625RgbResponse qcm_rare625_rgb_response(float3 c, float s) {
    if (!qcm_rare625_rgb_finite(c.x)||!qcm_rare625_rgb_finite(c.y)
        ||!qcm_rare625_rgb_finite(c.z)||!qcm_rare625_rgb_finite(s)) {
        return qcm_Rare625RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v4026 = s + -0.10000000149011612;
    precise float v4027 = clamp(v4026,0.0,1.0);
    precise float v4028 = v4027 * 1.1111111640930176;
    precise float v4029 = min(s,0.10000000149011612);
    precise float v4030 = 1.0 - v4028;
    precise float v4031 = clamp(v4030,0.0,1.0);
    precise float v4032 = v4031 * c.x;
    precise float v4033 = v4031 * c.y;
    precise float v4034 = v4031 * c.z;
    precise float v4035 = clamp(v4032,0.0,1.0);
    precise float v4036 = clamp(v4033,0.0,1.0);
    precise float v4037 = clamp(v4034,0.0,1.0);
    precise float v4038 = v4028 * c.x;
    precise float v4039 = v4028 * c.y;
    precise float v4040 = v4028 * c.z;
    precise float v4041 = v4038 + v4029;
    precise float v4042 = v4039 + v4029;
    precise float v4043 = v4040 + v4029;
    precise float v4044 = clamp(v4041,0.0,1.0);
    precise float v4045 = clamp(v4042,0.0,1.0);
    precise float v4046 = clamp(v4043,0.0,1.0);
    // Explicit finite cut rejects overflow before clamped storage can conceal it.
    if (!qcm_rare625_rgb_finite(v4038)||!qcm_rare625_rgb_finite(v4039)
        ||!qcm_rare625_rgb_finite(v4040)||!qcm_rare625_rgb_finite(v4041)
        ||!qcm_rare625_rgb_finite(v4042)||!qcm_rare625_rgb_finite(v4043)) {
        return qcm_Rare625RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare625RgbResponse_make(float3(v4035, v4036, v4037),float3(v4044, v4045, v4046),1u,0u);
}