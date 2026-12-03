// Complete value records and forward-used function declarations.
struct qcm_Rare917RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare917RgbResponse qcm_Rare917RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare917_rgb_finite(float x);
qcm_Rare917RgbResponse qcm_rare917_rgb_response(float3 c, float s);
// Own PS 91763a3a6b3cfcdafb45999e78941585db7621800cb66ceaca75ab5bd3318f7d.
// F4607--4627 / SSA3742..3762; C3719..3721/S3731 independent source inputs.
// Caller sampled-preview C/S are origin1, not original post-layer/scene phis.

qcm_Rare917RgbResponse qcm_Rare917RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare917RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare917_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare917RgbResponse qcm_rare917_rgb_response(float3 c, float s) {
    if (!qcm_rare917_rgb_finite(c.x)||!qcm_rare917_rgb_finite(c.y)||!qcm_rare917_rgb_finite(c.z)||!qcm_rare917_rgb_finite(s)) {
        return qcm_Rare917RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3742 = s + -0.10000000149011612;
    precise float v3743 = clamp(v3742,0.0,1.0);
    precise float v3744 = v3743 * 1.1111111640930176;
    precise float v3745 = min(s,0.10000000149011612);
    precise float v3746 = 1.0 - v3744;
    precise float v3747 = clamp(v3746,0.0,1.0);
    precise float v3748 = v3747 * c.x;
    precise float v3749 = v3747 * c.y;
    precise float v3750 = v3747 * c.z;
    precise float v3751 = clamp(v3748,0.0,1.0);
    precise float v3752 = clamp(v3749,0.0,1.0);
    precise float v3753 = clamp(v3750,0.0,1.0);
    precise float v3754 = v3744 * c.x;
    precise float v3755 = v3744 * c.y;
    precise float v3756 = v3744 * c.z;
    precise float v3757 = v3754 + v3745;
    precise float v3758 = v3755 + v3745;
    precise float v3759 = v3756 + v3745;
    precise float v3760 = clamp(v3757,0.0,1.0);
    precise float v3761 = clamp(v3758,0.0,1.0);
    precise float v3762 = clamp(v3759,0.0,1.0);
    // Finite pre-saturation products/additions must not conceal overflow.
    if (!qcm_rare917_rgb_finite(v3754)||!qcm_rare917_rgb_finite(v3755)||!qcm_rare917_rgb_finite(v3756)||!qcm_rare917_rgb_finite(v3757)||!qcm_rare917_rgb_finite(v3758)||!qcm_rare917_rgb_finite(v3759)) {
        return qcm_Rare917RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare917RgbResponse_make(float3(v3751, v3752, v3753),float3(v3760, v3761, v3762),1u,0u);
}