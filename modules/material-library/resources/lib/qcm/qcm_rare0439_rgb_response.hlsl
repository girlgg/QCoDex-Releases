// Complete value records and forward-used function declarations.
struct qcm_Rare0439RgbResponse { float3 cd; float3 f0; uint computed; uint issues; };
qcm_Rare0439RgbResponse qcm_Rare0439RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues);
bool qcm_rare0439_rgb_finite(float x);
qcm_Rare0439RgbResponse qcm_rare0439_rgb_response(float3 c, float s);
// Own PS 0439a17177d934e5c097c4621508ce3a2453d65385078209bb68be8ebd011d1b.
// F4718--4738 / SSA3837..3857; C3814..3816/S3826 independent source inputs.
// Caller sampled-preview C/S are origin1, not original post-layer/scene phis.

qcm_Rare0439RgbResponse qcm_Rare0439RgbResponse_make(float3 cd, float3 f0, uint computed, uint issues) { qcm_Rare0439RgbResponse result_struct = {cd, f0, computed, issues}; return result_struct; }
bool qcm_rare0439_rgb_finite(float x) { return (asuint(x)&0x7fffffffu)<0x7f800000u; }
qcm_Rare0439RgbResponse qcm_rare0439_rgb_response(float3 c, float s) {
    if (!qcm_rare0439_rgb_finite(c.x)||!qcm_rare0439_rgb_finite(c.y)||!qcm_rare0439_rgb_finite(c.z)||!qcm_rare0439_rgb_finite(s)) {
        return qcm_Rare0439RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    precise float v3837 = s + -0.10000000149011612;
    precise float v3838 = clamp(v3837,0.0,1.0);
    precise float v3839 = v3838 * 1.1111111640930176;
    precise float v3840 = min(s,0.10000000149011612);
    precise float v3841 = 1.0 - v3839;
    precise float v3842 = clamp(v3841,0.0,1.0);
    precise float v3843 = v3842 * c.x;
    precise float v3844 = v3842 * c.y;
    precise float v3845 = v3842 * c.z;
    precise float v3846 = clamp(v3843,0.0,1.0);
    precise float v3847 = clamp(v3844,0.0,1.0);
    precise float v3848 = clamp(v3845,0.0,1.0);
    precise float v3849 = v3839 * c.x;
    precise float v3850 = v3839 * c.y;
    precise float v3851 = v3839 * c.z;
    precise float v3852 = v3849 + v3840;
    precise float v3853 = v3850 + v3840;
    precise float v3854 = v3851 + v3840;
    precise float v3855 = clamp(v3852,0.0,1.0);
    precise float v3856 = clamp(v3853,0.0,1.0);
    precise float v3857 = clamp(v3854,0.0,1.0);
    // Finite pre-saturation products/additions must not conceal overflow.
    if (!qcm_rare0439_rgb_finite(v3849)||!qcm_rare0439_rgb_finite(v3850)||!qcm_rare0439_rgb_finite(v3851)||!qcm_rare0439_rgb_finite(v3852)||!qcm_rare0439_rgb_finite(v3853)||!qcm_rare0439_rgb_finite(v3854)) {
        return qcm_Rare0439RgbResponse_make(((float3)(0.0)),((float3)(0.0)),0u,4u);
    }
    return qcm_Rare0439RgbResponse_make(float3(v3846, v3847, v3848),float3(v3855, v3856, v3857),1u,0u);
}