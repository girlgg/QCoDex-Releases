// Complete value records and forward-used function declarations.
struct qcm_Rare0065RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare0065RgbResponse qcm_Rare0065RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare0065_rgb_finite(float x);
qcm_Rare0065RgbResponse qcm_rare0065_rgb_response(float3 c, float s);
// Own PS0065af67 RGB response; exact own F4951--4971 / SSA4025..4045.
// C/S are this caller's existing sampled preview carriers (origin1), not native post-weather values.
// All material-specific Log, MFP, amount, film, lights and RT consumers remain outside this bounded leaf.

qcm_Rare0065RgbResponse qcm_Rare0065RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare0065RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare0065_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare0065RgbResponse qcm_rare0065_rgb_response(float3 c, float s) {
    if (!qcm_rare0065_rgb_finite(c.x)||!qcm_rare0065_rgb_finite(c.y)
        ||!qcm_rare0065_rgb_finite(c.z)||!qcm_rare0065_rgb_finite(s)) {
        return qcm_Rare0065RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v4025 = s + -0.10000000149011612;
    precise float v4026 = clamp(v4025,0.0,1.0);
    precise float v4027 = v4026 * 1.1111111640930176;
    precise float v4028 = min(s,0.10000000149011612);
    precise float v4029 = 1.0 - v4027;
    precise float v4030 = clamp(v4029,0.0,1.0);
    precise float v4031 = v4030 * c.x;
    precise float v4032 = v4030 * c.y;
    precise float v4033 = v4030 * c.z;
    precise float v4034 = clamp(v4031,0.0,1.0);
    precise float v4035 = clamp(v4032,0.0,1.0);
    precise float v4036 = clamp(v4033,0.0,1.0);
    precise float v4037 = v4027 * c.x;
    precise float v4038 = v4027 * c.y;
    precise float v4039 = v4027 * c.z;
    precise float v4040 = v4037 + v4028;
    precise float v4041 = v4038 + v4028;
    precise float v4042 = v4039 + v4028;
    precise float v4043 = clamp(v4040,0.0,1.0);
    precise float v4044 = clamp(v4041,0.0,1.0);
    precise float v4045 = clamp(v4042,0.0,1.0);
    // Reject nonfinite pre-saturation carriers; never consume failed zero storage.
    if (!qcm_rare0065_rgb_finite(v4037)||!qcm_rare0065_rgb_finite(v4038)
        ||!qcm_rare0065_rgb_finite(v4039)||!qcm_rare0065_rgb_finite(v4040)
        ||!qcm_rare0065_rgb_finite(v4041)||!qcm_rare0065_rgb_finite(v4042)) {
        return qcm_Rare0065RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare0065RgbResponse_make(float3(v4034, v4035, v4036),float3(v4043, v4044, v4045),1u,0u);
}