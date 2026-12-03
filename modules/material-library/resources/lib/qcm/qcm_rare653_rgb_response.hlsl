// Complete value records and forward-used function declarations.
struct qcm_Rare653RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare653RgbResponse qcm_Rare653RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare653_rgb_finite(float x);
qcm_Rare653RgbResponse qcm_rare653_rgb_response(float3 c, float s);
// Own PS 653f0ab2a1d8644445b4327b4fb97d0d0ca6c3392d488beb0cd440552f24e8b5.
// Physical F4950--4970, SSA4024..4044; C3998/3999/4000 and S4013 are independent inputs.
// Caller sampled preview carriers have origin1; this is not a native post-scene-phi assertion.

qcm_Rare653RgbResponse qcm_Rare653RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare653RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare653_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare653RgbResponse qcm_rare653_rgb_response(float3 c, float s) {
    if (!qcm_rare653_rgb_finite(c.x)||!qcm_rare653_rgb_finite(c.y)
        ||!qcm_rare653_rgb_finite(c.z)||!qcm_rare653_rgb_finite(s)) {
        return qcm_Rare653RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v4024 = s + -0.10000000149011612;
    precise float v4025 = clamp(v4024,0.0,1.0);
    precise float v4026 = v4025 * 1.1111111640930176;
    precise float v4027 = min(s,0.10000000149011612);
    precise float v4028 = 1.0 - v4026;
    precise float v4029 = clamp(v4028,0.0,1.0);
    precise float v4030 = v4029 * c.x;
    precise float v4031 = v4029 * c.y;
    precise float v4032 = v4029 * c.z;
    precise float v4033 = clamp(v4030,0.0,1.0);
    precise float v4034 = clamp(v4031,0.0,1.0);
    precise float v4035 = clamp(v4032,0.0,1.0);
    precise float v4036 = v4026 * c.x;
    precise float v4037 = v4026 * c.y;
    precise float v4038 = v4026 * c.z;
    precise float v4039 = v4036 + v4027;
    precise float v4040 = v4037 + v4027;
    precise float v4041 = v4038 + v4027;
    precise float v4042 = clamp(v4039,0.0,1.0);
    precise float v4043 = clamp(v4040,0.0,1.0);
    precise float v4044 = clamp(v4041,0.0,1.0);
    // Explicit finite cut rejects overflow before clamped storage can conceal it.
    if (!qcm_rare653_rgb_finite(v4036)||!qcm_rare653_rgb_finite(v4037)
        ||!qcm_rare653_rgb_finite(v4038)||!qcm_rare653_rgb_finite(v4039)
        ||!qcm_rare653_rgb_finite(v4040)||!qcm_rare653_rgb_finite(v4041)) {
        return qcm_Rare653RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare653RgbResponse_make(float3(v4033, v4034, v4035),float3(v4042, v4043, v4044),1u,0u);
}